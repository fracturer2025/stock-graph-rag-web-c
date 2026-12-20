# 股票信息管理与智能分析系统 · 全功能一体化 Web 平台（纯 C 语言后端）

北京林业大学《数据结构 A（课程设计）》本地一体化图形界面实现，采用 **纯 C 语言（Winsock2 + WinHTTP 原生 API）** 构建本地 HTTP 服务端，零第三方库依赖、离线可用，完整集成任务书 **第 1～14 关、第 17～21 关** 全部核心数据结构与算法（第 15～16 关在华为人才在线昇腾 NPU 平台完成）。

---

## 一、快速运行方式（零配置，双击即用）

1. 直接双击根目录下的 **`启动全功能一体化Web系统.bat`**（或直接运行 `stock_web_system.exe`）。
2. 程序将自动加载 `stocks.txt`（300 支股票）、`detail/`（300 个每日行情文件）、`entity.txt`（1,439 个图谱实体）与 `relation.txt`（2,700 条三元组 / 5,400 条无向弧），并在默认浏览器打开 **`http://127.0.0.1:8080`**（若 8080 被占用则自动顺延至 `8081 ~ 8089`）。
3. 按 `Ctrl + C` 或关闭黑色控制台窗口即可安全停止服务。

---

## 二、从源码编译方式（Windows MSVC）

### 方式 A：一键自动编译（推荐）
直接双击 **`一键重新编译.bat`**，脚本会自动搜索本机 Visual Studio 的 `vcvars64.bat` 并编译生成 `stock_web_system.exe`。

### 方式 B：命令行手动编译
在 **x64 Native Tools Command Prompt for VS** 中进入本目录执行：
```bat
cl.exe /nologo /W3 /O2 /utf-8 /TC unified_server.c stock_data.c stock_algos.c kg_qa_core.c /Fe:stock_web_system.exe /link /STACK:16777216
```
> 依赖系统原生库 `ws2_32.lib`、`winhttp.lib`、`shell32.lib`（源码已通过 `#pragma comment(lib, ...)` 自动链接，无需额外安装任何外部依赖）。

---

## 三、项目目录结构说明

```text
├── stock_web_system.exe            # 编译好的纯 C 一体化 Web 服务端
├── 启动全功能一体化Web系统.bat       # 双击启动服务并自动打开浏览器
├── 一键重新编译.bat                 # 一键重新编译全部 C 源码
├── README.md                       # 本说明文档
│
├── unified_server.c                # Winsock2 HTTP 服务端与 1-21 关全部 REST API 路由
├── stock_data.h / stock_data.c     # 第 1-3 关：顺序表 SqList 加载、删除、修改与持久化
├── stock_algos.h / stock_algos.c   # 第 4-14 关：7 种查找+ASL、4 种排序+KCN/RMN；第 17-20 关 BF 抽取与图谱推荐
├── kg_qa_core.h / kg_qa_core.c     # 第 19/21 关：邻接表 ALGraph、多跳检索、零幻觉拦截与 WinHTTP 大模型调用
│
├── web/                            # 原生 HTML5/CSS3/JS 前端（零外部 CDN 依赖）
│   ├── index.html                  # 6 大功能模块界面骨架
│   ├── style.css                   # 流光粒子 + 毛玻璃视觉样式系统
│   └── app.js                      # 全部交互逻辑、收盘价走势图、ASL/成交量图表与图 7 知识图谱画布
│
├── stocks.txt                      # 300 支股票基本信息原始数据
├── detail/                         # 300 个股票每日行情 .txt 文件
├── entity.txt / relation.txt       # 知识图谱实体（1,439 个）与三元组（2,700 条）
├── llm_config.txt                  # 大模型 API 配置文件（API_KEY 留空则自动启用离线零幻觉图谱引擎）
├── new_stocks.txt                  # 第 2-3 关执行删除/修改后的持久化输出文件
├── sort_result.txt                 # 第 11-14 关执行排序后的持久化输出文件（含 KCN/RMN）
└── input.txt / result.txt          # 第 21 关问答输入/输出持久化文件
```

---

## 四、Web 平台 6 大集成模块对照表

| 导航模块 | 对应关卡 | 核心实现与可视化亮点 |
| :--- | :--- | :--- |
| **📊 系统总览** | 全局 | 实时展示 300 支股票、1,439 实体、5,400 无向弧，动态绘制 **7 种查找算法成功 ASL 对数对比图** |
| **📋 信息维护** | 第 1～3 关 | 顺序表浏览与关键词筛选、按位序 `pos` 查询全 18 字段、**历史收盘价折线+成交量图**、删除/修改写回 `new_stocks.txt` 及一键复原 |
| **🔍 7 种查找与 ASL** | 第 4～10 关 | 顺序 / 折半(冒泡) / BST / 3 阶 B 树 / 128 叉字典树前缀 / 开放地址散列 / 链地址散列（`m=400, p=397`），支持一键全量对比 |
| **📈 4 种排序统计** | 第 11～14 关 | 直接插入 / 快速 / 大根堆 Top 3 / 归并行业日汇总，实时统计 **KCN / RMN**、绘制阶梯柱状图并保存至 `sort_result.txt`（显示绝对路径） |
| **🧩 抽取与图谱推荐** | 第 17、18、20 关 | BF 通配符 `*` 实体识别、4 组规则关系三元组抽取、知识图谱股票推荐（严格按 `8→0` 关系顺序输出） |
| **🤖 AI 问答与图谱** | 第 19、21 关 | 1:1 还原任务书图 7（10 色圆内文字交互图谱、拖拽、双击下钻、全屏、导出 PNG）+ 图 8 引用角标 `[1]` 脉冲联动 Graph-RAG 问答 |

---

## 五、大模型 API 配置与离线模式说明

复制根目录 `llm_config.example.txt` 为 `llm_config.txt`（`llm_config.txt` 已被 `.gitignore` 忽略以防泄露密钥；也可直接在网页右上角「⚙️ 配置」中修改并持久化）：
- **在线模式**：填入兼容 OpenAI 格式的 `API_KEY`、`BASE_URL`、`MODEL` 并设 `USE_API=1`，后端通过 WinHTTP 调用在线大模型结合邻接表三元组生成回答。
- **离线零幻觉模式**：若 `API_KEY` 留空、`USE_API=0` 或无网络连接，系统自动无缝切换至本地知识图谱确定性生成引擎，所有超出图谱范围的提问均严格拦截并返回 `知识图谱中无相关内容`。
