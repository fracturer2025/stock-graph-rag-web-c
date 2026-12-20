/*========================================================================
 * 股票信息管理与智能分析系统 · 全功能一体化 Web 前端引擎（覆盖第 1-21 关）
 *========================================================================*/

let currentTab = "overview";
let currentUseApi = true;
let hasServerKey = false;
let currentSortAlgo = "insertion";
let graphInitialized = false;
let crudInitialDetailLoaded = false;
let lastTrendDetails = [];

function isDarkTheme() {
  return document.documentElement.getAttribute("data-theme") !== "light";
}

/*================ 一、全局导航与系统状态 ================*/

function switchTab(tabId) {
  currentTab = tabId;
  document.querySelectorAll(".nav-item").forEach((b) => {
    b.classList.toggle("active", b.getAttribute("data-tab") === tabId);
  });
  document.querySelectorAll(".tab-page").forEach((p) => {
    p.classList.toggle("active", p.id === "tab-" + tabId);
  });

  if (tabId === "crud") {
    loadStockTable().then(() => {
      if (!crudInitialDetailLoaded) {
        crudInitialDetailLoaded = true;
        loadStockDetail(1);
      }
    });
  } else if (tabId === "sort") {
    ensureSortMetaLoaded();
  } else if (tabId === "ai_kg") {
    setTimeout(() => {
      resizeCanvas();
      if (!graphInitialized) {
        graphInitialized = true;
        fetchAndRenderEntitySubgraph("东航物流,东方创业", "full");
      } else {
        fitGraphToViewport(false);
      }
    }, 40);
  }
}
window.switchTab = switchTab;

document.querySelectorAll(".nav-item").forEach((btn) => {
  btn.addEventListener("click", () => switchTab(btn.getAttribute("data-tab")));
});

function renderAslChart(asl) {
  const container = document.getElementById("ov-asl-bars");
  if (!asl) return;
  const rows = [
    { name: "顺序查找 (4关)", val: asl.seq, color: "#ef4444" },
    { name: "字典树前缀 (8关)", val: asl.trie, color: "#f59e0b" },
    { name: "二叉排序树 (6关)", val: asl.bst, color: "#8b5cf6" },
    { name: "折半查找 (5关)", val: asl.binary, color: "#3b82f6" },
    { name: "3 阶 B 树 (7关)", val: asl.btree, color: "#06b6d4" },
    { name: "开放地址散列 (9关)", val: asl.hash_open, color: "#10b981" },
    { name: "链地址散列 (10关)", val: asl.hash_chain, color: "#059669" },
  ];
  const maxLog = Math.max(...rows.map((r) => Math.log10(r.val + 1)), 1);
  container.innerHTML = rows.map((r) => {
    const pct = Math.max(10, Math.round((Math.log10(r.val + 1) / maxLog) * 100));
    const crown = r.val < 1.5 ? " 🏆" : "";
    return `<div class="asl-row">
      <span class="asl-name">${r.name}</span>
      <div class="asl-track"><div class="asl-fill" style="width:${pct}%;background:linear-gradient(90deg,${r.color},${r.color}cc)"></div></div>
      <span class="asl-num">${Number(r.val).toFixed(2)}${crown}</span>
    </div>`;
  }).join("");
}

async function loadSystemStatus() {
  try {
    const res = await fetch("/api/status");
    const d = await res.json();
    if (!d.ok) return;
    hasServerKey = !!d.has_key;
    currentUseApi = !!d.use_api;
    document.getElementById("ov-stocks").textContent = d.stock_count;
    document.getElementById("ov-vex").textContent = d.vexnum;
    document.getElementById("ov-arc").textContent = d.arcnum * 2;
    document.getElementById("ov-llm").textContent = (currentUseApi && hasServerKey) ? d.model : "本地图谱引擎";
    document.getElementById("sb-conn-status").innerHTML = `<span class="pulse-dot"></span>后端已连接 (${d.stock_count} 支股票)`;

    renderAslChart(d.asl);

    const statusText = document.getElementById("kg-status-text");
    const modeDesc = (currentUseApi && hasServerKey) ? `在线大模型 (${d.model})` : "本地零幻觉图谱引擎";
    statusText.textContent = `ALGraph ${d.vexnum} 实体 · ${d.arcnum} 三元组 ｜ ${modeDesc}`;
    document.getElementById("cfg-url").value = d.base_url || "";
    document.getElementById("cfg-model").value = d.model || "";
    updateContextBanner(d.focus_stock || "");
    renderModeButton();
  } catch (e) {
    document.getElementById("sb-conn-status").textContent = "● 未连接后端服务";
  }
}

/*================ 二、第 1~3 关：股票基本信息维护 ================*/

function showCrudFeedback(msg, isOk) {
  const el = document.getElementById("crud-feedback");
  el.textContent = msg;
  el.className = "alert-bar " + (isOk ? "ok" : "err");
}

async function loadStockTable() {
  const kw = document.getElementById("crud-filter-input").value.trim();
  const res = await fetch("/api/stocks/list", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ keyword: kw, offset: 0, limit: 300 }),
  });
  const data = await res.json();
  const tbody = document.getElementById("crud-table-body");
  tbody.innerHTML = "";
  (data.items || []).forEach((s) => {
    const tr = document.createElement("tr");
    tr.innerHTML = `<td>${s.pos}</td><td>${s.stockcode}</td><td><strong>${s.indusname}</strong></td>
      <td>${s.sname}</td><td>${s.briname}</td><td>${s.listexchange}</td><td>${s.city}</td><td>${s.detail_count}</td>`;
    tr.addEventListener("click", () => {
      tbody.querySelectorAll("tr").forEach((r) => r.classList.remove("selected-row"));
      tr.classList.add("selected-row");
      document.getElementById("crud-pos-input").value = s.pos;
      loadStockDetail(s.pos);
    });
    tbody.appendChild(tr);
  });
}

async function loadStockDetail(pos) {
  const res = await fetch("/api/stocks/detail", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ pos: Number(pos) }),
  });
  const data = await res.json();
  if (!data.ok) {
    showCrudFeedback(data.message || "查询失败", false);
    return;
  }
  const s = data.stock;
  document.getElementById("crud-detail-title").textContent = `[位序 #${s.pos}] ${s.indusname} (${s.stockcode}) 完整档案`;
  document.getElementById("crud-detail-meta").innerHTML = `
    <div class="kv-item"><b>英文名：</b>${s.sname}</div>
    <div class="kv-item"><b>上市交易所：</b>${s.listexchange}</div>
    <div class="kv-item span2"><b>机构名称：</b>${s.wholecompany}</div>
    <div class="kv-item"><b>行业编码：</b>${s.briname}</div>
    <div class="kv-item"><b>行业二级类：</b>${s.seccate}</div>
    <div class="kv-item"><b>行业大类：</b>${s.pricate}</div>
    <div class="kv-item"><b>省 / 市：</b>${s.provin} · ${s.city}</div>
    <div class="kv-item"><b>上市日期：</b>${s.launchdate}</div>
    <div class="kv-item"><b>法人：</b>${s.legalper}</div>
    <div class="kv-item span2"><b>注册地址：</b>${s.addr}</div>
    <div class="kv-item span2"><b>主营业务：</b>${s.mainbus}</div>
  `;
  const kbody = document.getElementById("crud-kline-body");
  kbody.innerHTML = "";
  const dets = s.details || [];
  drawStockTrendSparkline(dets);
  if (dets.length === 0) {
    kbody.innerHTML = `<tr><td colspan="8" style="text-align:center;color:#94a3b8;">该股票暂无每日行情记录 (detail_count = 0)</td></tr>`;
  } else {
    dets.forEach((d) => {
      const tr = document.createElement("tr");
      tr.innerHTML = `<td>${d.date}</td><td>${d.open.toFixed(3)}</td><td>${d.close.toFixed(3)}</td>
        <td>${d.high.toFixed(3)}</td><td>${d.low.toFixed(3)}</td><td>${d.volume.toFixed(3)}</td>
        <td>${d.changerate}</td><td>${d.risefallrate}</td>`;
      kbody.appendChild(tr);
    });
  }
}

/* 绘制第 1 关历史收盘价折线图 + 底部成交量柱状图 */
function drawStockTrendSparkline(details) {
  lastTrendDetails = details || [];
  const cv = document.getElementById("stock-trend-canvas");
  const rangeBadge = document.getElementById("crud-price-range");
  if (!cv) return;
  const dark = isDarkTheme();
  const rect = cv.getBoundingClientRect();
  const W = Math.max(320, Math.floor(rect.width || 460));
  const H = 120;
  const dpr = window.devicePixelRatio || 1;
  cv.width = W * dpr;
  cv.height = H * dpr;
  const g = cv.getContext("2d");
  g.setTransform(dpr, 0, 0, dpr, 0, 0);
  g.clearRect(0, 0, W, H);

  if (!details || details.length < 2) {
    rangeBadge.textContent = "暂无走势数据";
    g.fillStyle = dark ? "#64748b" : "#94a3b8";
    g.font = "12px 'Microsoft YaHei',sans-serif";
    g.textAlign = "center";
    g.fillText("该股票无历史日行情记录", W / 2, H / 2);
    return;
  }

  // detail 文件通常按时间倒序或正序，按日期升序绘制走势
  const sorted = [...details].sort((a, b) => a.date.localeCompare(b.date));
  const closes = sorted.map((d) => d.close);
  const vols = sorted.map((d) => d.volume);
  const minP = Math.min(...closes);
  const maxP = Math.max(...closes);
  const maxV = Math.max(...vols, 1);
  const spanP = Math.max(0.01, maxP - minP);

  rangeBadge.textContent = `区间 ${sorted[0].date} ~ ${sorted[sorted.length - 1].date} ｜ 最低 ${minP.toFixed(2)} / 最高 ${maxP.toFixed(2)}`;

  const padL = 8, padR = 8, padT = 12, padB = 18;
  const plotW = W - padL - padR;
  const plotH = H - padT - padB;

  // 水平参考虚线
  g.save();
  g.strokeStyle = dark ? "rgba(148, 163, 184, 0.14)" : "rgba(148, 163, 184, 0.25)";
  g.setLineDash([3, 3]);
  g.lineWidth = 1;
  [0.25, 0.6].forEach((ratio) => {
    const gy = padT + plotH * ratio;
    g.beginPath();
    g.moveTo(padL, gy);
    g.lineTo(W - padR, gy);
    g.stroke();
  });
  g.restore();

  // 底部成交量柱
  const barW = Math.max(1.5, plotW / sorted.length - 1);
  g.fillStyle = dark ? "rgba(129, 140, 248, 0.24)" : "rgba(99, 102, 241, 0.16)";
  sorted.forEach((d, i) => {
    const x = padL + (i / (sorted.length - 1)) * plotW;
    const vh = (d.volume / maxV) * (plotH * 0.34);
    g.fillRect(x - barW / 2, padT + plotH - vh, barW, vh);
  });

  // 渐变面积填充
  const grad = g.createLinearGradient(0, padT, 0, padT + plotH);
  if (dark) {
    grad.addColorStop(0, "rgba(56, 189, 248, 0.30)");
    grad.addColorStop(1, "rgba(99, 102, 241, 0.01)");
  } else {
    grad.addColorStop(0, "rgba(79, 70, 229, 0.26)");
    grad.addColorStop(1, "rgba(79, 70, 229, 0.01)");
  }
  g.beginPath();
  sorted.forEach((d, i) => {
    const x = padL + (i / (sorted.length - 1)) * plotW;
    const y = padT + plotH - ((d.close - minP) / spanP) * (plotH * 0.85);
    if (i === 0) g.moveTo(x, y);
    else g.lineTo(x, y);
  });
  g.lineTo(padL + plotW, padT + plotH);
  g.lineTo(padL, padT + plotH);
  g.closePath();
  g.fillStyle = grad;
  g.fill();

  // 收盘价主折线（暗黑模式下带霓虹青蓝渐变）
  const lineGrad = g.createLinearGradient(padL, 0, W - padR, 0);
  if (dark) {
    lineGrad.addColorStop(0, "#818cf8");
    lineGrad.addColorStop(1, "#38bdf8");
  } else {
    lineGrad.addColorStop(0, "#4f46e5");
    lineGrad.addColorStop(1, "#0ea5e9");
  }
  g.save();
  if (dark) {
    g.shadowColor = "rgba(56, 189, 248, 0.5)";
    g.shadowBlur = 8;
  }
  g.beginPath();
  let lastX = padL, lastY = padT;
  sorted.forEach((d, i) => {
    const x = padL + (i / (sorted.length - 1)) * plotW;
    const y = padT + plotH - ((d.close - minP) / spanP) * (plotH * 0.85);
    if (i === 0) g.moveTo(x, y);
    else g.lineTo(x, y);
    lastX = x; lastY = y;
  });
  g.strokeStyle = lineGrad;
  g.lineWidth = 2.2;
  g.stroke();
  g.restore();

  // 最新收盘价光点
  g.beginPath();
  g.arc(lastX, lastY, 3.5, 0, Math.PI * 2);
  g.fillStyle = dark ? "#38bdf8" : "#4f46e5";
  g.fill();

  // 首尾日期标注
  g.fillStyle = dark ? "#94a3b8" : "#64748b";
  g.font = "10.5px Consolas, sans-serif";
  g.textAlign = "left";
  g.fillText(sorted[0].date, padL, H - 3);
  g.textAlign = "right";
  g.fillText(sorted[sorted.length - 1].date, W - padR, H - 3);
}

document.getElementById("crud-pos-btn").addEventListener("click", () => {
  loadStockDetail(document.getElementById("crud-pos-input").value);
});
document.getElementById("crud-filter-btn").addEventListener("click", loadStockTable);
document.getElementById("crud-filter-input").addEventListener("keydown", (e) => { if (e.key === "Enter") loadStockTable(); });

document.getElementById("crud-del-btn").addEventListener("click", async () => {
  const name = document.getElementById("crud-del-name").value.trim();
  if (!name) return;
  const res = await fetch("/api/stocks/delete", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ indusname: name }),
  });
  const d = await res.json();
  if (d.ok) {
    showCrudFeedback(`✓ 第 2 关删除成功：已删除「${d.deleted.indusname} (${d.deleted.stockcode})」，剩余 ${d.remaining} 支股票并已写入 ${d.saved_file}`, true);
    loadStockTable();
    loadSystemStatus();
  } else {
    showCrudFeedback("✗ " + (d.message || "删除失败"), false);
  }
});

document.getElementById("crud-mod-btn").addEventListener("click", async () => {
  const name = document.getElementById("crud-mod-name").value.trim();
  const comp = document.getElementById("crud-mod-comp").value.trim();
  const res = await fetch("/api/stocks/modify", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ indusname: name, wholecompany: comp }),
  });
  const d = await res.json();
  if (d.ok) {
    showCrudFeedback(`✓ 第 3 关修改成功：「${d.stock.indusname}」公司全称已更新为「${d.stock.wholecompany}」并写入 ${d.saved_file}`, true);
    loadStockTable();
    loadStockDetail(d.stock.pos);
  } else {
    showCrudFeedback("✗ " + (d.message || "修改失败"), false);
  }
});

document.getElementById("crud-reset-btn").addEventListener("click", async () => {
  const res = await fetch("/api/stocks/reset", { method: "POST" });
  const d = await res.json();
  if (d.ok) {
    showCrudFeedback(`✓ 已重新从原始 stocks.txt 恢复全部 ${d.total_stocks} 支股票数据！`, true);
    loadStockTable();
    loadSystemStatus();
  }
});

/*================ 三、第 4~10 关：7 种查找策略与 ASL 对比 ================*/

async function runSearchUI(customAlgo, customQ) {
  const algo = customAlgo || document.getElementById("search-algo-select").value;
  const q = (customQ !== undefined ? customQ : document.getElementById("search-query-input").value).trim();
  if (!q) return;

  const res = await fetch("/api/search", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ algo, query: q }),
  });
  const data = await res.json();
  const list = data.mode === "all" ? (data.results || []) : [data.result];
  const tbody = document.getElementById("search-res-tbody");
  tbody.innerHTML = "";

  let sampleMatches = [];
  list.forEach((r) => {
    const tr = document.createElement("tr");
    const statusBadge = r.found
      ? `<span class="tag green">查找成功</span>`
      : `<span class="tag red">查找失败</span>`;
    tr.innerHTML = `<td><strong>${r.algo_name}</strong></td><td>${statusBadge}</td>
      <td><b>${r.comparisons}</b> 次</td><td><b style="color:var(--accent-bright)">${Number(r.asl).toFixed(2)}</b></td>
      <td>${r.extra_pos}</td><td>${Number(r.elapsed_us).toFixed(1)} μs</td><td style="color:var(--text-muted)">${r.note}</td>`;
    tbody.appendChild(tr);
    if (r.found && r.matches && r.matches.length > sampleMatches.length) {
      sampleMatches = r.matches;
    }
  });

  const cards = document.getElementById("search-match-cards");
  const title = document.getElementById("search-match-title");
  if (sampleMatches.length === 0) {
    title.textContent = `🎯 未查找到匹配「${q}」的股票（查找失败）`;
    cards.innerHTML = `<div style="color:#94a3b8;font-size:13px;">提示：除第 8 关字典树支持英文名前缀外，其余 6 种算法按完整英文名精确查找。</div>`;
  } else {
    title.textContent = `🎯 命中的股票详细信息（共 ${sampleMatches.length} 支）`;
    cards.innerHTML = sampleMatches.map((s) => `
      <div class="stock-mini-card" style="cursor:pointer" title="点击查看全部 18 项字段与历史走势图" onclick="jumpToStockArchive(${s.pos})">
        <h4>${s.indusname} · ${s.stockcode} <small style="color:#64748b">(#${s.pos} · 点击看全量档案与走势 →)</small></h4>
        <div><b>英文名：</b>${s.sname}</div>
        <div><b>机构全称：</b>${s.wholecompany}</div>
        <div><b>行业与地区：</b>${s.briname} (${s.seccate}) · ${s.listexchange} · ${s.city}</div>
        <div><b>主营业务：</b>${s.mainbus}</div>
      </div>
    `).join("");
  }
}

document.getElementById("search-run-btn").addEventListener("click", () => runSearchUI());
document.getElementById("search-query-input").addEventListener("keydown", (e) => { if (e.key === "Enter") runSearchUI(); });
document.querySelectorAll(".s-chip").forEach((c) => {
  c.addEventListener("click", () => {
    const a = c.getAttribute("data-algo");
    const q = c.getAttribute("data-q");
    document.getElementById("search-algo-select").value = a;
    document.getElementById("search-query-input").value = q;
    runSearchUI(a, q);
  });
});

/*================ 四、第 11~14 关：4 种排序算法与 KCN/RMN ================*/

let sortMetaLoaded = false;
async function ensureSortMetaLoaded() {
  if (sortMetaLoaded) return;
  const res = await fetch("/api/sort/meta");
  const d = await res.json();
  if (!d.ok) return;
  sortMetaLoaded = true;
  const dlD = document.getElementById("dl-dates");
  const dlC = document.getElementById("dl-cities");
  const dlB = document.getElementById("dl-brinames");
  dlD.innerHTML = (d.dates || []).map((x) => `<option value="${x}">`).join("");
  dlC.innerHTML = (d.cities || []).map((x) => `<option value="${x}">`).join("");
  dlB.innerHTML = (d.brinames || []).map((x) => `<option value="${x}">`).join("");
  if (d.dates && d.dates.length > 0) {
    document.getElementById("sort-date-input").value = d.dates[0];
  }
  runSortUI();
}

function updateSortControlsForAlgo(algo) {
  currentSortAlgo = algo;
  const dateWrap = document.getElementById("sort-date-wrap");
  const paramWrap = document.getElementById("sort-param-wrap");
  const paramLbl = document.getElementById("sort-param-label");
  const paramInp = document.getElementById("sort-param-input");

  if (algo === "insertion") {
    dateWrap.classList.remove("hidden");
    paramWrap.classList.add("hidden");
  } else if (algo === "quick") {
    dateWrap.classList.remove("hidden");
    paramWrap.classList.remove("hidden");
    paramLbl.textContent = "指定城市：";
    paramInp.setAttribute("list", "dl-cities");
    paramInp.value = "上海市";
  } else if (algo === "heap") {
    dateWrap.classList.remove("hidden");
    paramWrap.classList.remove("hidden");
    paramLbl.textContent = "行业编码：";
    paramInp.setAttribute("list", "dl-brinames");
    paramInp.value = "C39";
  } else if (algo === "merge") {
    dateWrap.classList.add("hidden");
    paramWrap.classList.remove("hidden");
    paramLbl.textContent = "行业编码：";
    paramInp.setAttribute("list", "dl-brinames");
    paramInp.value = "C39";
  }
}

document.querySelectorAll("#sort-subtabs .subtab").forEach((btn) => {
  btn.addEventListener("click", () => {
    document.querySelectorAll("#sort-subtabs .subtab").forEach((b) => b.classList.remove("active"));
    btn.classList.add("active");
    updateSortControlsForAlgo(btn.getAttribute("data-algo"));
    runSortUI();
  });
});

async function runSortUI() {
  const dateStr = document.getElementById("sort-date-input").value.trim();
  const param = document.getElementById("sort-param-input").value.trim();
  const res = await fetch("/api/sort", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ algo: currentSortAlgo, date: dateStr, param }),
  });
  const d = await res.json();
  document.getElementById("sort-kpi-cnt").textContent = d.count;
  document.getElementById("sort-kpi-kcn").textContent = d.kcn;
  document.getElementById("sort-kpi-rmn").textContent = d.rmn;
  document.getElementById("sort-kpi-us").textContent = `${Number(d.elapsed_us).toFixed(1)} μs`;
  document.getElementById("sort-table-title").textContent = `${d.algo_name} — ${d.desc}`;

  const pathBanner = document.getElementById("sort-path-banner");
  const pathCode = document.getElementById("sort-saved-path");
  if (d.saved_file) {
    pathCode.textContent = d.saved_file;
    pathBanner.classList.remove("hidden");
  }

  /* 绘制排序成交量阶梯分布图（取前 12 条） */
  const barWrap = document.getElementById("sort-bar-chart");
  const sample = (d.items || []).slice(0, 12);
  const maxVol = Math.max(...sample.map((x) => x.volume), 1);
  barWrap.innerHTML = sample.length === 0
    ? `<div style="color:#94a3b8;font-size:13px;">当前条件下无交易记录</div>`
    : sample.map((it, idx) => {
        const lbl = currentSortAlgo === "merge" ? it.date : `${it.indusname}`;
        const pct = Math.max(6, Math.round((it.volume / maxVol) * 100));
        const col = currentSortAlgo === "heap" ? "#f59e0b" : (idx % 2 === 0 ? "#4f46e5" : "#6366f1");
        const volTxt = it.volume >= 1e8 ? (it.volume / 1e8).toFixed(2) + "亿" : (it.volume >= 1e4 ? (it.volume / 1e4).toFixed(1) + "万" : it.volume.toFixed(0));
        return `<div class="asl-row">
          <span class="asl-name">#${it.rank} ${lbl}</span>
          <div class="asl-track"><div class="asl-fill" style="width:${pct}%;background:${col}"></div></div>
          <span class="asl-num">${volTxt}</span>
        </div>`;
      }).join("");

  const thead = document.getElementById("sort-thead");
  const tbody = document.getElementById("sort-tbody");
  tbody.innerHTML = "";

  if (currentSortAlgo === "merge") {
    thead.innerHTML = `<tr><th>序号</th><th>行业编码</th><th>交易日期</th><th>当日行业总成交量</th><th>当日行业总成交额</th></tr>`;
    (d.items || []).forEach((it) => {
      const tr = document.createElement("tr");
      tr.innerHTML = `<td>${it.rank}</td><td>${it.briname}</td><td><strong>${it.date}</strong></td>
        <td style="color:var(--accent-bright);font-weight:700">${it.volume.toFixed(3)}</td><td>${it.turnover.toFixed(3)}</td>`;
      tbody.appendChild(tr);
    });
  } else {
    thead.innerHTML = `<tr><th>排序位次</th><th>股票代码</th><th>股票简称</th><th>行业编码</th><th>城市</th><th>日期</th><th>当日成交量</th><th>收盘价</th></tr>`;
    (d.items || []).forEach((it) => {
      const tr = document.createElement("tr");
      tr.innerHTML = `<td>${it.rank}</td><td>${it.stockcode}</td><td><strong>${it.indusname}</strong></td>
        <td>${it.briname}</td><td>${it.city}</td><td>${it.date}</td>
        <td style="color:var(--accent-bright);font-weight:700">${it.volume.toFixed(3)}</td><td>${it.close.toFixed(3)}</td>`;
      tbody.appendChild(tr);
    });
  }
}

document.getElementById("sort-run-btn").addEventListener("click", runSortUI);
document.getElementById("copy-sort-path-btn").addEventListener("click", async () => {
  const txt = document.getElementById("sort-saved-path").textContent;
  const btn = document.getElementById("copy-sort-path-btn");
  try {
    await navigator.clipboard.writeText(txt);
    btn.textContent = "✓ 已复制";
    setTimeout(() => { btn.textContent = "📋 复制路径"; }, 1600);
  } catch (e) {
    btn.textContent = "请手动选中复制";
  }
});

/*================ 五、第 17~20 关：BF 规则抽取 & 知识图谱股票推荐 ================*/

async function runEntityIE() {
  const rule = document.getElementById("ie-ent-rule").value.trim();
  const text = document.getElementById("ie-ent-text").value;
  const res = await fetch("/api/ie/entity", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ rule, text }),
  });
  const d = await res.json();
  const box = document.getElementById("ie-ent-out");
  if (d.count === 0) {
    box.textContent = "无匹配";
  } else {
    box.textContent = `共识别出 ${d.count} 个实体：\n` + d.entities.map((e, i) => `[${i + 1}] ${e}`).join("\n");
  }
}

async function runRelationIE() {
  const entity1 = document.getElementById("ie-rel-e1").value.trim();
  const entity2 = document.getElementById("ie-rel-e2").value.trim();
  const text = document.getElementById("ie-rel-text").value;
  const res = await fetch("/api/ie/relation", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ entity1, entity2, text }),
  });
  const d = await res.json();
  const box = document.getElementById("ie-rel-out");
  if (d.count === 0) {
    box.textContent = "实体之间不存在关系";
  } else {
    box.textContent = `共抽取出 ${d.count} 条关系三元组：\n` +
      d.triples.map((t) => `${t.entity1}-${t.relation}-${t.entity2}`).join("\n");
  }
}

async function runKGRecommend(customEntity) {
  const ent = (customEntity !== undefined ? customEntity : document.getElementById("rec-entity-input").value).trim();
  if (!ent) return;
  const res = await fetch("/api/kg/recommend", {
    method: "POST",
    headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ entity: ent }),
  });
  const d = await res.json();
  const sum = document.getElementById("rec-summary");
  const out = document.getElementById("rec-output");
  if (!d.found) {
    sum.textContent = "Entity not found.（知识图谱中不存在该实体顶点）";
    out.innerHTML = "";
    return;
  }
  sum.textContent = `命中实体「${d.entity}」（类型：${d.entity_type}），共推荐 ${d.stock_count} 支股票（严格按关系 8 → 0 顺序输出）：`;
  out.innerHTML = (d.stocks || []).map((st) => `
    <div class="rec-card">
      <h4>${st.stock}</h4>
      ${st.triples.map((t) => `<div class="rec-line">${st.stock}-><b>${t.rel}</b>->${t.val}</div>`).join("")}
    </div>
  `).join("");
}

document.getElementById("ie-ent-run").addEventListener("click", runEntityIE);
document.getElementById("ie-ent-demo").addEventListener("click", () => {
  document.getElementById("ie-ent-rule").value = "****隶属于";
  document.getElementById("ie-ent-text").value = "乐鑫科技隶属于乐鑫信息科技（上海）股份有限公司，属于信息传输、软件和信息技术服务业行业大类。其主营业务：从事物联网Wi-Fi MCU通信芯片及其模组的研发、设计及销售。";
  runEntityIE();
});
document.getElementById("ie-rel-run").addEventListener("click", runRelationIE);
document.getElementById("ie-rel-demo").addEventListener("click", () => {
  document.getElementById("ie-rel-e1").value = "同惠电子";
  document.getElementById("ie-rel-e2").value = "电子测量仪器的研发、生产与销售";
  document.getElementById("ie-rel-text").value = "同惠电子是一家在北京证券交易所上市的企业，于2021年1月11日挂牌交易。同惠电子专注于电子测量仪器的研发、生产与销售。";
  runRelationIE();
});
document.getElementById("rec-run-btn").addEventListener("click", () => runKGRecommend());
document.getElementById("rec-entity-input").addEventListener("keydown", (e) => { if (e.key === "Enter") runKGRecommend(); });
document.querySelectorAll(".rec-chip").forEach((c) => {
  c.addEventListener("click", () => {
    const e = c.getAttribute("data-e");
    document.getElementById("rec-entity-input").value = e;
    runKGRecommend(e);
  });
});
document.getElementById("rec-jump-graph-btn").addEventListener("click", () => {
  const ent = document.getElementById("rec-entity-input").value.trim() || "C40";
  switchTab("ai_kg");
  setTimeout(() => {
    document.getElementById("entity-search-input").value = ent;
    fetchAndRenderEntitySubgraph(ent, "compact");
  }, 80);
});

/*================ 六、第 19/21 关：AI 大模型问答 + 图 7 知识图谱画布 ================*/

const workspaceLayout = document.getElementById("workspace-layout");
const appShell = document.getElementById("app-shell");
const splitResizer = document.getElementById("split-resizer");
const chatList = document.getElementById("chat-list");
const questionInput = document.getElementById("question-input");
const sendBtn = document.getElementById("send-btn");
const modeSwitchBtn = document.getElementById("mode-switch-btn");
const toggleConfigBtn = document.getElementById("toggle-config-btn");
const configPanel = document.getElementById("config-panel");
const saveConfigBtn = document.getElementById("save-config-btn");
const clearChatBtn = document.getElementById("clear-chat-btn");
const saveMsg = document.getElementById("cfg-save-msg");
const contextBanner = document.getElementById("context-banner");
const focusStockName = document.getElementById("focus-stock-name");
const resetFocusBtn = document.getElementById("reset-focus-btn");
const graphSubtitle = document.getElementById("graph-subtitle");
const graphStatsBadge = document.getElementById("graph-stats-badge");
const densityBtn = document.getElementById("density-btn");
const fitGraphBtn = document.getElementById("fit-graph-btn");
const exportPngBtn = document.getElementById("export-png-btn");
const fullscreenGraphBtn = document.getElementById("fullscreen-graph-btn");
const entitySearchInput = document.getElementById("entity-search-input");
const entitySearchBtn = document.getElementById("entity-search-btn");
const canvasEmpty = document.getElementById("canvas-empty");
const canvasEmptyText = document.getElementById("canvas-empty-text");
const restoreFig7Btn = document.getElementById("restore-fig7-btn");
const nodeInspector = document.getElementById("node-inspector");
const inspTypeBadge = document.getElementById("insp-type-badge");
const inspMeta = document.getElementById("insp-meta");
const inspFullText = document.getElementById("insp-full-text");
const inspCloseBtn = document.getElementById("insp-close-btn");
const inspExpandBtn = document.getElementById("insp-expand-btn");
const inspAskBtn = document.getElementById("insp-ask-btn");
const canvas = document.getElementById("kg-canvas");
const ctx = canvas.getContext("2d");

let graphDensity = "compact";
let lastGraphSource = { type: "preset", spec: "东航物流,东方创业" };

const ENTITY_STYLES = {
  0: { name: "股票简称", fill: "#f3c68f", border: "#c98a3d", text: "#3b2106" },
  1: { name: "机构",     fill: "#4ade80", border: "#16a34a", text: "#064e3b" },
  2: { name: "上市交易所", fill: "#f97316", border: "#c2410c", text: "#ffffff" },
  3: { name: "行业编码", fill: "#f49ac2", border: "#db2777", text: "#500724" },
  4: { name: "行业大类", fill: "#2563eb", border: "#1d4ed8", text: "#ffffff" },
  5: { name: "行业二级类", fill: "#fbbf24", border: "#b45309", text: "#451a03" },
  6: { name: "省份",     fill: "#c026d3", border: "#86198f", text: "#ffffff" },
  7: { name: "城市",     fill: "#ef4444", border: "#b91c1c", text: "#ffffff" },
  8: { name: "地址",     fill: "#38bdf8", border: "#0284c7", text: "#082f49" },
  9: { name: "主营业务", fill: "#0d9488", border: "#0f766e", text: "#ffffff" },
};

function updateContextBanner(name) {
  if (name && name.trim()) { focusStockName.textContent = name; contextBanner.classList.remove("hidden"); }
  else contextBanner.classList.add("hidden");
}
function renderModeButton() {
  if (currentUseApi && hasServerKey) { modeSwitchBtn.textContent = "🌐 在线 API"; modeSwitchBtn.className = "pill-btn active-api"; }
  else { modeSwitchBtn.textContent = "⚡ 离线图谱"; modeSwitchBtn.className = "pill-btn active-local"; }
}

modeSwitchBtn.addEventListener("click", async () => {
  currentUseApi = !currentUseApi;
  await fetch("/api/config", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify({ api_key: "__KEEP__", use_api: currentUseApi ? "1" : "0" }) });
  await loadSystemStatus();
});
toggleConfigBtn.addEventListener("click", () => { configPanel.classList.toggle("hidden"); saveMsg.textContent = ""; });
saveConfigBtn.addEventListener("click", async () => {
  const k = document.getElementById("cfg-key").value.trim();
  const res = await fetch("/api/config", {
    method: "POST", headers: { "Content-Type": "application/json" },
    body: JSON.stringify({ api_key: k === "" ? "__KEEP__" : k, base_url: document.getElementById("cfg-url").value.trim(), model: document.getElementById("cfg-model").value.trim(), use_api: "1" }),
  });
  if ((await res.json()).ok) { document.getElementById("cfg-key").value = ""; saveMsg.textContent = "✓ 已保存"; await loadSystemStatus(); }
});
resetFocusBtn.addEventListener("click", async () => { await fetch("/api/reset_context", { method: "POST" }); updateContextBanner(""); });
clearChatBtn.addEventListener("click", async () => {
  await fetch("/api/reset_context", { method: "POST" }); updateContextBanner("");
  chatList.innerHTML = "";
  appendAssistantMessage("【会话已重置】", "对话历史与焦点记忆已清空。", [], null);
});

fullscreenGraphBtn.addEventListener("click", () => {
  const isFull = workspaceLayout.classList.toggle("graph-fullscreen");
  fullscreenGraphBtn.textContent = isFull ? "🗗 退出全屏" : "⛶ 全屏";
  setTimeout(() => { resizeCanvas(); fitGraphToViewport(true); }, 30);
});

let isResizingSplit = false;
splitResizer.addEventListener("mousedown", (e) => { isResizingSplit = true; splitResizer.classList.add("dragging"); e.preventDefault(); });
window.addEventListener("mousemove", (e) => {
  if (!isResizingSplit) return;
  const rect = workspaceLayout.getBoundingClientRect();
  const ratio = Math.min(68, Math.max(30, ((e.clientX - rect.left) / rect.width) * 100));
  appShell.style.flex = `0 0 ${ratio}%`;
  resizeCanvas(); drawGraph();
});
window.addEventListener("mouseup", () => { if (isResizingSplit) { isResizingSplit = false; splitResizer.classList.remove("dragging"); resizeCanvas(); fitGraphToViewport(true); } });

function appendUserMessage(text) {
  const row = document.createElement("div"); row.className = "msg-row user";
  const b = document.createElement("div"); b.className = "user-bubble"; b.textContent = text;
  row.appendChild(b); chatList.appendChild(row); chatList.scrollTop = chatList.scrollHeight;
}

function renderAnswerWithCitations(container, text, detailsEl, itemMap, evById) {
  container.innerHTML = "";
  const regex = /\[(\d+)\]/g; let last = 0, m;
  while ((m = regex.exec(text)) !== null) {
    if (m.index > last) container.appendChild(document.createTextNode(text.slice(last, m.index)));
    const id = parseInt(m[1], 10);
    const a = document.createElement("a"); a.className = "cite-ref"; a.textContent = `[${id}]`;
    a.addEventListener("click", () => {
      const ev = evById[id];
      if (detailsEl && itemMap[id]) {
        detailsEl.open = true;
        itemMap[id].scrollIntoView({ behavior: "smooth", block: "nearest" });
        itemMap[id].classList.add("flash-highlight");
        setTimeout(() => itemMap[id].classList.remove("flash-highlight"), 2000);
      }
      if (ev) pulseEdgeOnCanvas(ev.stock_vex, ev.target_vex, ev.id);
    });
    container.appendChild(a); last = regex.lastIndex;
  }
  if (last < text.length) container.appendChild(document.createTextNode(text.slice(last)));
}

function appendAssistantMessage(badgeText, answerText, evidences, meta) {
  const row = document.createElement("div"); row.className = "msg-row assistant";
  const card = document.createElement("div"); card.className = "assistant-card";
  const hdr = document.createElement("div"); hdr.className = "card-header-line";
  const badge = document.createElement("span"); badge.className = "api-badge"; badge.textContent = badgeText;
  hdr.appendChild(badge);
  if (meta && meta.perfText) { const p = document.createElement("span"); p.className = "perf-meta"; p.textContent = meta.perfText; hdr.appendChild(p); }
  card.appendChild(hdr);
  if (meta && meta.warn) { const w = document.createElement("div"); w.className = "warn-banner"; w.textContent = "⚠️ " + meta.warn; card.appendChild(w); }
  const body = document.createElement("div"); body.className = "answer-body"; card.appendChild(body);

  let details = null; const itemMap = {}, evById = {};
  if (Array.isArray(evidences) && evidences.length > 0) {
    details = document.createElement("details"); details.className = "evidence-box";
    const sum = document.createElement("summary"); sum.textContent = `查看检索依据 · ${evidences.length} 个片段`;
    details.appendChild(sum);
    const list = document.createElement("div"); list.className = "evidence-list";
    evidences.forEach((ev) => {
      evById[ev.id] = ev;
      const it = document.createElement("div"); it.className = "evidence-item";
      it.textContent = `[${ev.id}] ${ev.stock} -> ${ev.rel} -> ${ev.val}`;
      it.addEventListener("click", () => pulseEdgeOnCanvas(ev.stock_vex, ev.target_vex, ev.id));
      itemMap[ev.id] = it; list.appendChild(it);
    });
    details.appendChild(list); card.appendChild(details);
  }
  renderAnswerWithCitations(body, answerText, details, itemMap, evById);
  row.appendChild(card); chatList.appendChild(row); chatList.scrollTop = chatList.scrollHeight;
  return { row, badge, body };
}

async function sendQuestion(customQ) {
  const q = (customQ !== undefined ? customQ : questionInput.value).trim();
  if (!q) return;
  if (customQ === undefined) questionInput.value = "";
  appendUserMessage(q);
  sendBtn.disabled = true;
  const pending = appendAssistantMessage("【正在检索 ALGraph 邻接表...】", "正在执行语义消歧、子图检索与语言生成...", [], null);
  try {
    const res = await fetch("/api/ask", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify({ question: q, density: graphDensity }) });
    const d = await res.json();
    chatList.removeChild(pending.row);
    let badge = "【API 生成，请对照原文核实】";
    if (d.mode === "local_kg") badge = "【知识图谱检索生成，100% 源自原文】";
    else if (d.mode === "no_match") badge = "【知识边界安全拦截】";
    const perf = [`检索 ${Number(d.search_ms || 0).toFixed(2)} ms`];
    if (d.llm_ms > 0) perf.push(`大模型 ${(d.llm_ms / 1000).toFixed(2)} s`);
    if (d.matched_stocks > 0) perf.push(`命中 ${d.matched_stocks} 支股票`);
    appendAssistantMessage(badge, d.answer || "知识图谱中无相关内容", d.evidences || [], { perfText: perf.join(" · "), warn: d.warn || "" });
    updateContextBanner(d.focus_stock || "");
    clearPresetActive();
    lastGraphSource = { type: "qa", question: q, subgraph: d.subgraph };
    renderSubgraphPayload(d.subgraph, q);
  } catch (e) {
    pending.badge.textContent = "【请求异常】"; pending.body.textContent = "后端通信失败，请检查服务端是否运行。";
  } finally {
    sendBtn.disabled = false; questionInput.focus();
  }
}

sendBtn.addEventListener("click", () => sendQuestion());
questionInput.addEventListener("keydown", (e) => { if (e.key === "Enter" && !e.shiftKey) { e.preventDefault(); sendQuestion(); } });
document.querySelectorAll(".qa-chip").forEach((b) => b.addEventListener("click", () => sendQuestion(b.getAttribute("data-q"))));

/* 图 7 知识图谱画布渲染引擎 */
let graphNodes = [], graphEdges = [], nodeByVex = new Map();
let camX = 0, camY = 0, camScale = 1, targetCamX = 0, targetCamY = 0, targetCamScale = 1;
let hoveredNode = null, selectedNode = null, legendHighlightEt = null, draggingNode = null, panning = false;
let panStartX = 0, panStartY = 0, pulsedEdgeInfo = null, rafHandle = null, remainingAnimFrames = 0;

function resizeCanvas() {
  const rect = canvas.parentElement.getBoundingClientRect();
  const dpr = window.devicePixelRatio || 1;
  canvas.width = Math.max(300, Math.floor(rect.width * dpr));
  canvas.height = Math.max(300, Math.floor(rect.height * dpr));
  ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
}
window.addEventListener("resize", () => { if (currentTab === "ai_kg") { resizeCanvas(); drawGraph(); } });

function formatInnerCircleLabel(str) {
  if (!str) return "";
  let u = 0;
  for (let i = 0; i < str.length; i++) u += str.charCodeAt(i) > 255 ? 2 : 1.1;
  if (u <= 8.5) return str;
  let acc = 0, end = 0;
  for (let i = 0; i < str.length; i++) { acc += str.charCodeAt(i) > 255 ? 2 : 1.1; if (acc > 6.3) break; end = i + 1; }
  return str.slice(0, Math.max(2, end)) + "…";
}
function getNodeRadius(n) { return (n.isAnchor && graphNodes.length > 3) ? 31 : (n.et === 0 || n.subDeg >= 2 ? 28 : 25); }
function clearPresetActive() { document.querySelectorAll(".g-preset").forEach((b) => b.classList.remove("active")); }
function updateDensityBtnUI() {
  densityBtn.textContent = graphDensity === "full" ? "🌟 全量9属性" : "🧩 核心骨架";
  densityBtn.classList.toggle("active-toggle", graphDensity === "full");
}

async function fetchAndRenderEntitySubgraph(spec, forceDens) {
  const useDens = forceDens || graphDensity;
  if (forceDens) { graphDensity = forceDens; updateDensityBtnUI(); }
  const res = await fetch("/api/subgraph", { method: "POST", headers: { "Content-Type": "application/json" }, body: JSON.stringify({ entity: spec, density: useDens, max_stocks: useDens === "full" ? "6" : "12" }) });
  const d = await res.json();
  if (d.ok && d.subgraph) { lastGraphSource = { type: "entity", spec }; renderSubgraphPayload(d.subgraph, spec); }
}

densityBtn.addEventListener("click", async () => {
  graphDensity = graphDensity === "compact" ? "full" : "compact";
  updateDensityBtnUI();
  if (lastGraphSource.type === "entity" || lastGraphSource.type === "preset") await fetchAndRenderEntitySubgraph(lastGraphSource.spec);
  else {
    const ss = graphNodes.filter((n) => n.et === 0).map((n) => n.fullLabel);
    if (ss.length > 0) await fetchAndRenderEntitySubgraph(ss.slice(0, graphDensity === "full" ? 5 : 12).join(","));
  }
});
entitySearchBtn.addEventListener("click", () => { const v = entitySearchInput.value.trim(); if (v) { clearPresetActive(); fetchAndRenderEntitySubgraph(v); } });
entitySearchInput.addEventListener("keydown", (e) => { if (e.key === "Enter") entitySearchBtn.click(); });
document.querySelectorAll(".g-preset").forEach((b) => b.addEventListener("click", () => {
  clearPresetActive(); b.classList.add("active");
  const sp = b.getAttribute("data-spec"), ds = b.getAttribute("data-density");
  entitySearchInput.value = sp; fetchAndRenderEntitySubgraph(sp, ds);
}));
restoreFig7Btn.addEventListener("click", () => document.querySelector('.g-preset[data-spec="东航物流,东方创业"]').click());

function renderSubgraphPayload(sg, fallbackLabel) {
  closeNodeInspector(); pulsedEdgeInfo = null;
  if (!sg || !sg.nodes || sg.nodes.length === 0) {
    graphNodes = []; graphEdges = []; nodeByVex.clear();
    canvasEmpty.classList.remove("hidden");
    canvasEmptyText.textContent = `“${fallbackLabel || ""}”未命中知识图谱实体。`;
    graphStatsBadge.textContent = "0 节点"; drawGraph(); return;
  }
  canvasEmpty.classList.add("hidden");
  nodeByVex = new Map();
  graphNodes = sg.nodes.map((raw) => {
    const n = { vex: raw.vex, et: raw.et, typeName: raw.type_name, fullLabel: raw.label, innerLabel: formatInnerCircleLabel(raw.label), totalDeg: raw.total_deg || 1, isAnchor: !!raw.is_anchor, subDeg: 0, neighbors: new Set(), x: 0, y: 0, vx: 0, vy: 0, pinned: false };
    nodeByVex.set(n.vex, n); return n;
  });
  const pairCnt = new Map();
  graphEdges = [];
  for (const e of sg.edges || []) {
    const u = nodeByVex.get(e.source), v = nodeByVex.get(e.target);
    if (!u || !v) continue;
    u.subDeg++; v.subDeg++; u.neighbors.add(v.vex); v.neighbors.add(u.vex);
    const pk = Math.min(u.vex, v.vex) + "_" + Math.max(u.vex, v.vex);
    const pi = pairCnt.get(pk) || 0; pairCnt.set(pk, pi + 1);
    graphEdges.push({ source: u, target: v, rel: e.rel, citeId: e.cite_id || 0, pairKey: pk, pairIdx: pi, pairTotal: 1 });
  }
  for (const ge of graphEdges) ge.pairTotal = pairCnt.get(ge.pairKey) || 1;
  seedTopologicalPositions();
  for (let s = 0; s < 240; s++) stepPhysics(Math.max(0.15, 1 - s / 240));
  fitGraphToViewport(false);
  graphStatsBadge.textContent = `${graphNodes.length} 顶点 · ${graphEdges.length} 关系弧`;
  graphSubtitle.textContent = sg.title || "";
  requestRenderLoop(24);
}

function seedTopologicalPositions() {
  const stocks = graphNodes.filter((n) => n.et === 0), attrs = graphNodes.filter((n) => n.et !== 0);
  if (stocks.length === 1) {
    stocks[0].x = 0; stocks[0].y = 0;
    attrs.forEach((a, i) => { const ang = -Math.PI / 2 + (i * 2 * Math.PI) / Math.max(1, attrs.length); a.x = Math.cos(ang) * 170; a.y = Math.sin(ang) * 170; });
    return;
  }
  if (stocks.length === 2) {
    const [L, R] = stocks; L.x = -155; L.y = 10; R.x = 155; R.y = 10;
    const sh = attrs.filter((a) => a.neighbors.has(L.vex) && a.neighbors.has(R.vex));
    const lOnly = attrs.filter((a) => a.neighbors.has(L.vex) && !a.neighbors.has(R.vex));
    const rOnly = attrs.filter((a) => a.neighbors.has(R.vex) && !a.neighbors.has(L.vex));
    sh.forEach((n, i) => { n.x = 0; n.y = (i - (sh.length - 1) / 2) * 112; });
    lOnly.forEach((n, i) => { const ang = Math.PI - 1.85 + (lOnly.length > 1 ? (i * 3.7) / (lOnly.length - 1) : 1.85); n.x = L.x + Math.cos(ang) * 165; n.y = L.y + Math.sin(ang) * 165; });
    rOnly.forEach((n, i) => { const ang = -1.85 + (rOnly.length > 1 ? (i * 3.7) / (rOnly.length - 1) : 1.85); n.x = R.x + Math.cos(ang) * 165; n.y = R.y + Math.sin(ang) * 165; });
    return;
  }
  const sortedA = [...attrs].sort((a, b) => b.subDeg - a.subDeg);
  if (sortedA[0] && sortedA[0].subDeg >= 3) { sortedA[0].x = 0; sortedA[0].y = 0; }
  const ringR = Math.max(180, stocks.length * 22);
  stocks.forEach((s, i) => { const ang = -Math.PI / 2 + (i * 2 * Math.PI) / stocks.length; s.x = Math.cos(ang) * ringR; s.y = Math.sin(ang) * ringR; });
  sortedA.forEach((a, idx) => {
    if (a === sortedA[0] && a.subDeg >= 3) return;
    let cx = 0, cy = 0, cnt = 0;
    for (const v of a.neighbors) { const nb = nodeByVex.get(v); if (nb && nb.et === 0) { cx += nb.x; cy += nb.y; cnt++; } }
    if (cnt >= 2) { a.x = (cx / cnt) * 0.72 + ((idx % 3) - 1) * 26; a.y = (cy / cnt) * 0.72 + (((idx >> 1) % 3) - 1) * 26; }
    else if (cnt === 1) { const ang = Math.atan2(cy, cx) + ((idx % 5) - 2) * 0.24; a.x = cx + Math.cos(ang) * 148; a.y = cy + Math.sin(ang) * 148; }
    else { a.x = Math.cos(idx * 2.4) * (ringR + 115); a.y = Math.sin(idx * 2.4) * (ringR + 115); }
  });
}

function stepPhysics(alpha) {
  const N = graphNodes.length; if (N <= 1) return;
  for (let i = 0; i < N; i++) {
    const a = graphNodes[i];
    for (let j = i + 1; j < N; j++) {
      const b = graphNodes[j]; let dx = b.x - a.x, dy = b.y - a.y, d2 = dx * dx + dy * dy + 1;
      const dist = Math.sqrt(d2), f = (13000 * alpha) / d2;
      if (!a.pinned && a !== draggingNode) { a.vx -= (dx / dist) * f; a.vy -= (dy / dist) * f; }
      if (!b.pinned && b !== draggingNode) { b.vx += (dx / dist) * f; b.vy += (dy / dist) * f; }
    }
  }
  for (const e of graphEdges) {
    const a = e.source, b = e.target, dx = b.x - a.x, dy = b.y - a.y, dist = Math.hypot(dx, dy) || 1;
    const f = (dist - ((a.subDeg >= 5 || b.subDeg >= 5) ? 182 : 155)) * 0.065 * alpha;
    if (!a.pinned && a !== draggingNode) { a.vx += (dx / dist) * f; a.vy += (dy / dist) * f; }
    if (!b.pinned && b !== draggingNode) { b.vx -= (dx / dist) * f; b.vy -= (dy / dist) * f; }
  }
  for (const n of graphNodes) {
    if (n.pinned || n === draggingNode) { n.vx = 0; n.vy = 0; continue; }
    n.vx = (n.vx - n.x * 0.006 * alpha) * 0.76; n.vy = (n.vy - n.y * 0.006 * alpha) * 0.76;
    n.x += n.vx; n.y += n.vy;
  }
  for (let it = 0; it < 2; it++) {
    for (let i = 0; i < N; i++) {
      const a = graphNodes[i], rA = getNodeRadius(a);
      for (let j = i + 1; j < N; j++) {
        const b = graphNodes[j], minD = rA + getNodeRadius(b) + 34;
        const dx = b.x - a.x, dy = b.y - a.y, dist = Math.hypot(dx, dy) || 0.1;
        if (dist < minD) {
          const push = (minD - dist) * 0.5;
          if (!a.pinned && a !== draggingNode) { a.x -= (dx / dist) * push; a.y -= (dy / dist) * push; }
          if (!b.pinned && b !== draggingNode) { b.x += (dx / dist) * push; b.y += (dy / dist) * push; }
        }
      }
    }
  }
}

function fitGraphToViewport(animate = true) {
  if (graphNodes.length === 0) return;
  const rect = canvas.parentElement.getBoundingClientRect();
  const W = Math.max(300, rect.width), H = Math.max(300, rect.height);
  let minX = Infinity, maxX = -Infinity, minY = Infinity, maxY = -Infinity;
  for (const n of graphNodes) {
    const r = getNodeRadius(n) + 16;
    if (n.x - r < minX) minX = n.x - r; if (n.x + r > maxX) maxX = n.x + r;
    if (n.y - r < minY) minY = n.y - r; if (n.y + r > maxY) maxY = n.y + r;
  }
  const pad = 26;
  const sc = Math.min(1.3, Math.max(0.35, Math.min((W - pad * 2) / Math.max(120, maxX - minX), (H - pad * 2) / Math.max(120, maxY - minY))));
  targetCamScale = sc; targetCamX = -((minX + maxX) / 2) * sc; targetCamY = -((minY + maxY) / 2) * sc;
  if (!animate) { camScale = sc; camX = targetCamX; camY = targetCamY; drawGraph(); }
  else requestRenderLoop(26);
}
fitGraphBtn.addEventListener("click", () => fitGraphToViewport(true));

function requestRenderLoop(frames = 24) {
  remainingAnimFrames = Math.max(remainingAnimFrames, frames);
  if (rafHandle) return;
  function tick() {
    rafHandle = null; let more = false;
    if (Math.abs(camX - targetCamX) > 0.3 || Math.abs(camY - targetCamY) > 0.3 || Math.abs(camScale - targetCamScale) > 0.002) {
      camX += (targetCamX - camX) * 0.22; camY += (targetCamY - camY) * 0.22; camScale += (targetCamScale - camScale) * 0.22; more = true;
    }
    if (pulsedEdgeInfo && performance.now() < pulsedEdgeInfo.until) more = true; else pulsedEdgeInfo = null;
    if (remainingAnimFrames > 0) { remainingAnimFrames--; more = true; }
    drawGraph();
    if (more || draggingNode) rafHandle = requestAnimationFrame(tick);
  }
  rafHandle = requestAnimationFrame(tick);
}

function pulseEdgeOnCanvas(uVex, vVex, citeId) {
  const u = nodeByVex.get(uVex), v = nodeByVex.get(vVex);
  if (!u || !v) return;
  pulsedEdgeInfo = { uVex, vVex, citeId, until: performance.now() + 2500 };
  selectedNode = v; openNodeInspector(v);
  targetCamScale = Math.max(camScale, 0.9);
  targetCamX = -((u.x + v.x) / 2) * targetCamScale;
  targetCamY = -((u.y + v.y) / 2) * targetCamScale;
  requestRenderLoop(85);
}

function drawPill(g, x, y, w, h, r) {
  g.beginPath(); g.roundRect(x - w / 2, y - h / 2, w, h, r);
}

function renderSceneToContext(g, W, H, whiteBg) {
  const dark = !whiteBg && isDarkTheme();
  if (whiteBg) { g.fillStyle = "#fff"; g.fillRect(0, 0, W, H); } else g.clearRect(0, 0, W, H);
  if (graphNodes.length === 0) return;
  const focus = hoveredNode || selectedNode, now = performance.now();
  g.save(); g.translate(W / 2 + camX, H / 2 + camY); g.scale(camScale, camScale);

  for (const e of graphEdges) {
    const a = e.source, b = e.target, rA = getNodeRadius(a), rB = getNodeRadius(b);
    const dx = b.x - a.x, dy = b.y - a.y, dist = Math.hypot(dx, dy) || 1;
    if (dist <= rA + rB + 4) continue;
    const ux = dx / dist, uy = dy / dist;
    const isPulsed = pulsedEdgeInfo && ((a.vex === pulsedEdgeInfo.uVex && b.vex === pulsedEdgeInfo.vVex) || (a.vex === pulsedEdgeInfo.vVex && b.vex === pulsedEdgeInfo.uVex));
    let dimmed = legendHighlightEt !== null ? (a.et !== legendHighlightEt && b.et !== legendHighlightEt) : (focus ? (a !== focus && b !== focus) : false);
    g.save(); g.globalAlpha = dimmed ? 0.14 : 1;
    const curve = e.pairTotal > 1 ? (e.pairIdx - (e.pairTotal - 1) / 2) * 24 : 0;
    const cx = (a.x + b.x) / 2 - uy * curve, cy = (a.y + b.y) / 2 + ux * curve;
    const sx = a.x + ux * rA, sy = a.y + uy * rA;
    const edX = b.x - cx, edY = b.y - cy, edL = Math.hypot(edX, edY) || 1, ex = edX / edL, ey = edY / edL;
    const tx = b.x - ex * (rB + 1.5), ty = b.y - ey * (rB + 1.5);
    const col = dark
      ? (isPulsed ? "#38bdf8" : (e.citeId > 0 ? "#818cf8" : (focus && !dimmed ? "#cbd5e1" : "rgba(148, 163, 184, 0.56)")))
      : (isPulsed ? "#4f46e5" : (e.citeId > 0 ? "#6366f1" : (focus && !dimmed ? "#475569" : "#94a3b8")));
    g.strokeStyle = col; g.lineWidth = isPulsed ? 2.8 + Math.sin(now * 0.015) : (e.citeId > 0 ? 1.85 : 1.35);
    if (dark && (isPulsed || e.citeId > 0)) {
      g.shadowColor = isPulsed ? "rgba(56, 189, 248, 0.65)" : "rgba(129, 140, 248, 0.45)";
      g.shadowBlur = 8;
    }
    g.beginPath(); g.moveTo(sx, sy);
    if (Math.abs(curve) > 0.5) g.quadraticCurveTo(cx, cy, b.x - ex * (rB + 8), b.y - ey * (rB + 8));
    else g.lineTo(b.x - ex * (rB + 8), b.y - ey * (rB + 8));
    g.stroke();
    g.shadowColor = "transparent";
    g.fillStyle = col; g.beginPath(); g.moveTo(tx, ty);
    g.lineTo(tx - ex * 8 - ey * 3.8, ty - ey * 8 + ex * 3.8);
    g.lineTo(tx - ex * 8 + ey * 3.8, ty - ey * 8 - ex * 3.8);
    g.closePath(); g.fill();

    if (camScale >= 0.66 || graphEdges.length <= 28 || isPulsed || (focus && !dimmed)) {
      const mx = Math.abs(curve) > 0.5 ? 0.25 * sx + 0.5 * cx + 0.25 * tx : (sx + tx) / 2;
      const my = Math.abs(curve) > 0.5 ? 0.25 * sy + 0.5 * cy + 0.25 * ty : (sy + ty) / 2;
      let ang = Math.atan2(dy, dx); if (ang > Math.PI / 2 || ang < -Math.PI / 2) ang += Math.PI;
      const lbl = e.citeId > 0 ? `${e.rel}[${e.citeId}]` : e.rel;
      g.save(); g.translate(mx, my); g.rotate(ang);
      g.font = (e.citeId > 0 || isPulsed ? "600 10px" : "10px") + " 'Microsoft YaHei',sans-serif";
      drawPill(g, 0, 0, g.measureText(lbl).width + 10, 15, 5);
      if (dark) {
        g.fillStyle = isPulsed ? "rgba(14, 165, 233, 0.24)" : "rgba(11, 17, 34, 0.90)";
        g.fill();
        g.strokeStyle = isPulsed ? "rgba(56, 189, 248, 0.7)" : "rgba(148, 163, 184, 0.22)";
        g.lineWidth = 0.8;
        g.stroke();
        g.fillStyle = isPulsed ? "#38bdf8" : (e.citeId > 0 ? "#a5b4fc" : "#cbd5e1");
      } else {
        g.fillStyle = isPulsed ? "#eef2ff" : "rgba(252,253,255,0.92)";
        g.fill();
        g.fillStyle = isPulsed || e.citeId > 0 ? "#4338ca" : "#475569";
      }
      g.textAlign = "center"; g.textBaseline = "middle"; g.fillText(lbl, 0, 0.5);
      g.restore();
    }
    g.restore();
  }

  for (const n of graphNodes) {
    const st = ENTITY_STYLES[n.et] || ENTITY_STYLES[0], r = getNodeRadius(n);
    let dimmed = legendHighlightEt !== null ? (n.et !== legendHighlightEt) : (focus ? (n !== focus && !focus.neighbors.has(n.vex)) : false);
    const isSel = n === selectedNode || n === hoveredNode;
    const isP = pulsedEdgeInfo && (n.vex === pulsedEdgeInfo.uVex || n.vex === pulsedEdgeInfo.vVex);
    g.save(); g.globalAlpha = dimmed ? 0.18 : 1;
    if (isSel || isP) {
      g.beginPath(); g.arc(n.x, n.y, r + 7, 0, Math.PI * 2);
      g.fillStyle = dark ? "rgba(56, 189, 248, 0.25)" : "rgba(79,70,229,0.2)";
      g.fill();
    }
    g.shadowColor = dark ? "rgba(0, 0, 0, 0.55)" : "rgba(15,23,42,0.14)";
    g.shadowBlur = dark ? 14 : 7;
    g.shadowOffsetY = dark ? 4 : 2;
    g.beginPath(); g.arc(n.x, n.y, r, 0, Math.PI * 2); g.fillStyle = st.fill; g.fill();
    g.shadowColor = "transparent"; g.lineWidth = isSel || isP ? 3 : 2.1;
    g.strokeStyle = isSel || isP ? (dark ? "#38bdf8" : "#4338ca") : st.border;
    g.stroke();
    g.fillStyle = st.text; g.font = "600 11.5px 'Microsoft YaHei',sans-serif"; g.textAlign = "center"; g.textBaseline = "middle";
    g.fillText(n.innerLabel, n.x, n.y + 0.5);
    if (n === hoveredNode && n.fullLabel !== n.innerLabel) {
      const tip = `${st.name}：${n.fullLabel.length > 34 ? n.fullLabel.slice(0, 33) + "…" : n.fullLabel}`;
      g.font = "500 11.5px 'Microsoft YaHei',sans-serif";
      drawPill(g, n.x, n.y - r - 18, g.measureText(tip).width + 16, 24, 6);
      g.fillStyle = "rgba(9,13,26,0.94)"; g.fill(); g.fillStyle = "#f8fafc"; g.fillText(tip, n.x, n.y - r - 17.5);
    }
    g.restore();
  }
  g.restore();
}

function drawGraph() { const r = canvas.parentElement.getBoundingClientRect(); renderSceneToContext(ctx, r.width, r.height, false); }
function screenToWorld(cx, cy) { const r = canvas.getBoundingClientRect(); return { x: (cx - r.left - r.width / 2 - camX) / camScale, y: (cy - r.top - r.height / 2 - camY) / camScale }; }
function hitTestNode(wx, wy) { for (let i = graphNodes.length - 1; i >= 0; i--) { const n = graphNodes[i], r = getNodeRadius(n) + 2; if ((wx - n.x) ** 2 + (wy - n.y) ** 2 <= r * r) return n; } return null; }

function openNodeInspector(n) {
  const st = ENTITY_STYLES[n.et] || ENTITY_STYLES[0];
  inspTypeBadge.textContent = st.name; inspTypeBadge.style.background = st.border;
  inspMeta.textContent = `ALGraph 顶点 #${n.vex} · 度数 ${n.totalDeg}`;
  inspFullText.textContent = n.fullLabel; nodeInspector.classList.remove("hidden");
}
function closeNodeInspector() { selectedNode = null; nodeInspector.classList.add("hidden"); drawGraph(); }
inspCloseBtn.addEventListener("click", closeNodeInspector);
inspExpandBtn.addEventListener("click", () => {
  if (!selectedNode) return;
  let target = selectedNode.fullLabel;
  if (selectedNode.et >= 8) {
    const ps = Array.from(selectedNode.neighbors).map((v) => nodeByVex.get(v)).filter((x) => x && x.et === 0);
    if (ps.length > 0) target = ps[0].fullLabel;
  }
  entitySearchInput.value = target; clearPresetActive(); fetchAndRenderEntitySubgraph(target);
});
inspAskBtn.addEventListener("click", () => {
  if (!selectedNode) return;
  if (workspaceLayout.classList.contains("graph-fullscreen")) fullscreenGraphBtn.click();
  if (selectedNode.et === 0) sendQuestion(`${selectedNode.fullLabel}的主营业务、行业和上市交易所是什么？`);
  else if (selectedNode.et >= 2 && selectedNode.et <= 7) sendQuestion(`${selectedNode.fullLabel}有哪些股票？`);
});

let downPt = null;
canvas.addEventListener("mousedown", (e) => {
  const w = screenToWorld(e.clientX, e.clientY); downPt = { x: e.clientX, y: e.clientY };
  const hit = hitTestNode(w.x, w.y);
  if (hit) { draggingNode = hit; targetCamX = camX; targetCamY = camY; return; }
  panning = true; panStartX = e.clientX - camX; panStartY = e.clientY - camY; targetCamX = camX; targetCamY = camY;
});
window.addEventListener("mousemove", (e) => {
  if (draggingNode) { const w = screenToWorld(e.clientX, e.clientY); draggingNode.x = w.x; draggingNode.y = w.y; draggingNode.pinned = true; stepPhysics(0.18); drawGraph(); return; }
  if (panning) { camX = e.clientX - panStartX; camY = e.clientY - panStartY; targetCamX = camX; targetCamY = camY; drawGraph(); return; }
  if (currentTab !== "ai_kg") return;
  const r = canvas.getBoundingClientRect();
  if (e.clientX >= r.left && e.clientX <= r.right && e.clientY >= r.top && e.clientY <= r.bottom) {
    const hit = hitTestNode(screenToWorld(e.clientX, e.clientY).x, screenToWorld(e.clientX, e.clientY).y);
    if (hit !== hoveredNode) { hoveredNode = hit; canvas.style.cursor = hit ? "pointer" : "grab"; drawGraph(); }
  } else if (hoveredNode) { hoveredNode = null; drawGraph(); }
});
window.addEventListener("mouseup", (e) => {
  if (draggingNode && downPt && Math.hypot(e.clientX - downPt.x, e.clientY - downPt.y) < 5) { selectedNode = draggingNode; openNodeInspector(selectedNode); drawGraph(); }
  else if (panning && downPt && Math.hypot(e.clientX - downPt.x, e.clientY - downPt.y) < 4) closeNodeInspector();
  draggingNode = null; panning = false; downPt = null;
});
canvas.addEventListener("dblclick", (e) => { const hit = hitTestNode(screenToWorld(e.clientX, e.clientY).x, screenToWorld(e.clientX, e.clientY).y); if (hit) { selectedNode = hit; inspExpandBtn.click(); } });
canvas.addEventListener("wheel", (e) => {
  e.preventDefault(); const r = canvas.getBoundingClientRect();
  const mx = e.clientX - r.left - r.width / 2, my = e.clientY - r.top - r.height / 2;
  const ns = Math.min(2.8, Math.max(0.28, camScale * (e.deltaY < 0 ? 1.13 : 0.885)));
  camX = mx - (mx - camX) * (ns / camScale); camY = my - (my - camY) * (ns / camScale); camScale = ns;
  targetCamX = camX; targetCamY = camY; targetCamScale = ns; drawGraph();
}, { passive: false });
document.querySelectorAll(".lg-item").forEach((el) => {
  const et = parseInt(el.getAttribute("data-et"), 10);
  el.addEventListener("mouseenter", () => { legendHighlightEt = et; el.classList.add("active"); drawGraph(); });
  el.addEventListener("mouseleave", () => { legendHighlightEt = null; el.classList.remove("active"); drawGraph(); });
});
exportPngBtn.addEventListener("click", () => {
  if (graphNodes.length === 0) return;
  const r = canvas.parentElement.getBoundingClientRect(), W = Math.max(800, Math.floor(r.width)), H = Math.max(600, Math.floor(r.height));
  const off = document.createElement("canvas"); off.width = W * 2; off.height = H * 2;
  const octx = off.getContext("2d"); octx.scale(2, 2); renderSceneToContext(octx, W, H, true);
  const a = document.createElement("a"); a.download = `股票知识图谱子图_${Date.now()}.png`; a.href = off.toDataURL("image/png"); a.click();
});

/*================ 七、全局流光星轨粒子背景特效 & 主题切换引擎 ================*/
(function initThemeSwitcher() {
  const themeBtn = document.getElementById("toggle-theme-btn");
  if (!themeBtn) return;
  function syncBtn() {
    const dark = isDarkTheme();
    themeBtn.textContent = dark ? "🌙 极光暗黑" : "☀️ 极简浅色";
  }
  syncBtn();
  themeBtn.addEventListener("click", () => {
    const next = isDarkTheme() ? "light" : "dark";
    document.documentElement.setAttribute("data-theme", next);
    syncBtn();
    drawGraph();
    if (lastTrendDetails && lastTrendDetails.length > 0) {
      drawStockTrendSparkline(lastTrendDetails);
    }
  });
})();

(function initLuminousParticles() {
  const bgCanvas = document.getElementById("bg-particles-canvas");
  const toggleBtn = document.getElementById("toggle-fx-btn");
  if (!bgCanvas) return;
  const g = bgCanvas.getContext("2d");

  let W = window.innerWidth;
  let H = window.innerHeight;
  let fxEnabled = true;
  const mouse = { x: -9999, y: -9999 };

  const darkPalette = [
    "56, 189, 248",   // 霓虹青
    "129, 140, 248",  // 极光靛
    "192, 132, 252",  // 幻彩紫
    "34, 211, 238",   // 电光青
    "244, 114, 182",  // 星云粉
  ];
  const lightPalette = [
    "79, 70, 229",
    "139, 92, 246",
    "14, 165, 233",
    "56, 189, 248",
    "236, 72, 153",
  ];

  function resizeBg() {
    W = window.innerWidth;
    H = window.innerHeight;
    const dpr = Math.min(window.devicePixelRatio || 1, 2);
    bgCanvas.width = Math.floor(W * dpr);
    bgCanvas.height = Math.floor(H * dpr);
    g.setTransform(dpr, 0, 0, dpr, 0, 0);
  }
  resizeBg();
  window.addEventListener("resize", resizeBg);

  window.addEventListener("mousemove", (e) => {
    mouse.x = e.clientX;
    mouse.y = e.clientY;
  });
  window.addEventListener("mouseleave", () => {
    mouse.x = -9999;
    mouse.y = -9999;
  });

  const COUNT = 72;
  const particles = Array.from({ length: COUNT }, (_, idx) => ({
    x: Math.random() * W,
    y: Math.random() * H,
    vx: (Math.random() - 0.5) * 0.58,
    vy: (Math.random() - 0.5) * 0.58,
    r: 1.5 + Math.random() * 2.4,
    phase: Math.random() * Math.PI * 2,
    cIdx: idx % darkPalette.length,
  }));

  function frame() {
    if (fxEnabled) {
      const dark = isDarkTheme();
      const pal = dark ? darkPalette : lightPalette;
      const lineGain = dark ? 0.28 : 0.14;
      const mouseGain = dark ? 0.52 : 0.28;
      const haloGain = dark ? 0.26 : 0.13;
      const coreGain = dark ? 0.92 : 0.62;

      g.clearRect(0, 0, W, H);
      for (let i = 0; i < COUNT; i++) {
        const p = particles[i];
        const rgb = pal[p.cIdx];
        p.x += p.vx;
        p.y += p.vy;
        p.phase += 0.026;
        if (p.x < -20) p.x = W + 20;
        if (p.x > W + 20) p.x = -20;
        if (p.y < -20) p.y = H + 20;
        if (p.y > H + 20) p.y = -20;

        // 粒子之间星轨流光连线
        for (let j = i + 1; j < COUNT; j++) {
          const q = particles[j];
          const dx = q.x - p.x;
          const dy = q.y - p.y;
          const d = Math.hypot(dx, dy);
          if (d < 145) {
            const alpha = (1 - d / 145) * lineGain;
            g.strokeStyle = `rgba(${rgb}, ${alpha.toFixed(3)})`;
            g.lineWidth = dark ? 1.15 : 0.95;
            g.beginPath();
            g.moveTo(p.x, p.y);
            g.lineTo(q.x, q.y);
            g.stroke();
          }
        }

        // 鼠标周边微光磁吸连线
        const md = Math.hypot(mouse.x - p.x, mouse.y - p.y);
        if (md < 185) {
          const alpha = (1 - md / 185) * mouseGain;
          g.strokeStyle = dark ? `rgba(56, 189, 248, ${alpha.toFixed(3)})` : `rgba(99, 102, 241, ${alpha.toFixed(3)})`;
          g.lineWidth = 1.35;
          g.beginPath();
          g.moveTo(p.x, p.y);
          g.lineTo(mouse.x, mouse.y);
          g.stroke();
        }

        // 呼吸光晕粒子点
        const glow = 0.5 + 0.45 * Math.sin(p.phase);
        g.beginPath();
        g.arc(p.x, p.y, p.r * 3.1, 0, Math.PI * 2);
        g.fillStyle = `rgba(${rgb}, ${(glow * haloGain).toFixed(3)})`;
        g.fill();

        g.beginPath();
        g.arc(p.x, p.y, p.r, 0, Math.PI * 2);
        g.fillStyle = `rgba(${rgb}, ${(glow * coreGain).toFixed(3)})`;
        g.fill();
      }
    }
    requestAnimationFrame(frame);
  }
  requestAnimationFrame(frame);

  if (toggleBtn) {
    toggleBtn.addEventListener("click", () => {
      fxEnabled = !fxEnabled;
      toggleBtn.classList.toggle("active", fxEnabled);
      toggleBtn.textContent = fxEnabled ? "✦ 粒子：开" : "✦ 粒子：关";
      bgCanvas.classList.toggle("fx-off", !fxEnabled);
    });
  }
})();

/* 查找结果卡片点击直达完整 18 字段档案与走势图 */
function jumpToStockArchive(pos) {
  if (!pos || pos <= 0) return;
  switchTab("crud");
  setTimeout(() => {
    document.getElementById("crud-pos-input").value = pos;
    loadStockDetail(pos);
  }, 60);
}
window.jumpToStockArchive = jumpToStockArchive;

/*================ 八、初始化启动 ================*/
loadSystemStatus();
runSearchUI("all", "Espressif Technology");
runEntityIE();
runRelationIE();
runKGRecommend("C40");
const initTab = new URLSearchParams(window.location.search).get("tab");
if (initTab && document.getElementById("tab-" + initTab)) {
  switchTab(initTab);
}
