#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#ifndef _WINSOCK_DEPRECATED_NO_WARNINGS
#define _WINSOCK_DEPRECATED_NO_WARNINGS
#endif
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _MSC_VER
#pragma execution_character_set("utf-8")
#pragma comment(lib, "ws2_32.lib")
#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "shell32.lib")
#endif

#include "kg_qa_core.h"
#include "stock_data.h"
#include "stock_algos.h"

/*================ 一、邻接表 ALGraph 真实子图序列化（复用图 7 引擎） ================*/

static int CountVertexDegree(const ALGraph* G, int vex) {
    if (vex < 0 || vex >= G->vexnum) return 0;
    int deg = 0;
    ArcNode* p = G->vertices[vex].firstarc;
    while (p != NULL) { deg++; p = p->nextarc; }
    return deg;
}

typedef struct {
    int nodes[512];
    int nodeCount;
    int srcIdx[1024];
    int dstIdx[1024];
    int relIdx[1024];
    int citeId[1024];
    int edgeCount;
} SubgraphBuilder;

static int SubgraphEnsureNode(SubgraphBuilder* sb, int vex) {
    int i;
    for (i = 0; i < sb->nodeCount; i++) if (sb->nodes[i] == vex) return i;
    if (sb->nodeCount >= 512) return -1;
    sb->nodes[sb->nodeCount] = vex;
    return sb->nodeCount++;
}

static void SubgraphAddDirectedEdge(SubgraphBuilder* sb, int stockVex, int attrVex, int rel, int citeId) {
    int u = SubgraphEnsureNode(sb, stockVex);
    int v = SubgraphEnsureNode(sb, attrVex);
    if (u < 0 || v < 0) return;
    int i;
    for (i = 0; i < sb->edgeCount; i++) {
        if (sb->srcIdx[i] == u && sb->dstIdx[i] == v && sb->relIdx[i] == rel) {
            if (citeId > 0 && sb->citeId[i] == 0) sb->citeId[i] = citeId;
            return;
        }
    }
    if (sb->edgeCount >= 1024) return;
    sb->srcIdx[sb->edgeCount] = u;
    sb->dstIdx[sb->edgeCount] = v;
    sb->relIdx[sb->edgeCount] = rel;
    sb->citeId[sb->edgeCount] = citeId;
    sb->edgeCount++;
}

static void ExpandStocksIntoSubgraph(const ALGraph* G, SubgraphBuilder* sb, const int* stockVexes, int stockCount, bool fullAttrs) {
    bool showAll9 = fullAttrs || (stockCount <= 3);
    int i, rel;
    for (i = 0; i < stockCount; i++) {
        int sv = stockVexes[i];
        if (sv < 0 || sv >= G->vexnum || G->vertices[sv].entity != 0) continue;
        SubgraphEnsureNode(sb, sv);
        for (rel = 0; rel < 9; rel++) {
            if (!showAll9) {
                if (stockCount >= 8) {
                    if (rel != 1 && rel != 4 && rel != 6) continue;
                } else {
                    if (rel == 0 || rel == 3 || rel == 7 || rel == 8) continue;
                }
            }
            ArcNode* arc = G->vertices[sv].firstarc;
            while (arc != NULL) {
                if (arc->relationship == rel && G->vertices[arc->adjvex].entity != 0) {
                    SubgraphAddDirectedEdge(sb, sv, arc->adjvex, rel, 0);
                    break;
                }
                arc = arc->nextarc;
            }
        }
    }
}

static size_t SerializeSubgraphJson(const ALGraph* G, const SubgraphBuilder* sb, int anchorVex, int totalStocks, const char* title, char* out, size_t cap, size_t pos) {
    char eTitle[512];
    JsonEscape(title ? title : "", eTitle, sizeof(eTitle));
    pos += (size_t)snprintf(out + pos, cap - pos, "{\"title\":\"%s\",\"anchor_vex\":%d,\"total_stocks\":%d,\"nodes\":[", eTitle, anchorVex, totalStocks);
    int i;
    for (i = 0; i < sb->nodeCount && pos + 1024 < cap; i++) {
        int v = sb->nodes[i];
        int et = G->vertices[v].entity;
        char eLbl[2048], eType[64];
        JsonEscape(G->vertices[v].info, eLbl, sizeof(eLbl));
        JsonEscape((et >= 0 && et < 10) ? Entity[et] : "实体", eType, sizeof(eType));
        pos += (size_t)snprintf(out + pos, cap - pos,
            "%s{\"vex\":%d,\"et\":%d,\"type_name\":\"%s\",\"label\":\"%s\",\"total_deg\":%d,\"is_anchor\":%s}",
            (i > 0 ? "," : ""), v, et, eType, eLbl, CountVertexDegree(G, v), (v == anchorVex ? "true" : "false"));
    }
    pos += (size_t)snprintf(out + pos, cap - pos, "],\"edges\":[");
    for (i = 0; i < sb->edgeCount && pos + 512 < cap; i++) {
        int uV = sb->nodes[sb->srcIdx[i]], vV = sb->nodes[sb->dstIdx[i]], rel = sb->relIdx[i];
        char eRel[64];
        JsonEscape((rel >= 0 && rel < 9) ? Relationship[rel] : "关联", eRel, sizeof(eRel));
        pos += (size_t)snprintf(out + pos, cap - pos,
            "%s{\"source\":%d,\"target\":%d,\"rel_idx\":%d,\"rel\":\"%s\",\"cite_id\":%d}",
            (i > 0 ? "," : ""), uV, vV, rel, eRel, sb->citeId[i]);
    }
    pos += (size_t)snprintf(out + pos, cap - pos, "]}");
    return pos;
}

static void BuildSubgraphFromQAResult(const ALGraph* G, const KGSearchResult* kgRes, bool fullAttrs, int maxStocks, SubgraphBuilder* sb) {
    sb->nodeCount = 0; sb->edgeCount = 0;
    if (!kgRes || kgRes->count == 0) return;
    int stockList[128], stockCnt = 0;
    int maxPick = (maxStocks > 0 && maxStocks <= 60) ? maxStocks : 12;
    if (kgRes->anchorStockVex >= 0 && kgRes->anchorStockVex < G->vexnum && G->vertices[kgRes->anchorStockVex].entity == 0) {
        stockList[stockCnt++] = kgRes->anchorStockVex;
    }
    int i, j;
    for (i = 0; i < kgRes->count; i++) {
        int sv = kgRes->items[i].stockVex, tv = kgRes->items[i].targetVex, rel = kgRes->items[i].relIdx;
        if (sv < 0 || sv >= G->vexnum) continue;
        bool exists = false;
        for (j = 0; j < stockCnt; j++) if (stockList[j] == sv) { exists = true; break; }
        if (!exists) {
            if (stockCnt >= maxPick) continue;
            stockList[stockCnt++] = sv;
        }
        if (tv >= 0 && tv < G->vexnum) SubgraphAddDirectedEdge(sb, sv, tv, rel, i + 1);
    }
    ExpandStocksIntoSubgraph(G, sb, stockList, stockCnt, fullAttrs);
}

static void BuildSubgraphByEntityQuery(const ALGraph* G, const char* rawSpec, bool fullAttrs, int maxStocks, SubgraphBuilder* sb, int* outAnchor, int* outTotal, char* outTitle, size_t titleSize) {
    sb->nodeCount = 0; sb->edgeCount = 0; *outAnchor = -1; *outTotal = 0;
    char buf[512];
    snprintf(buf, sizeof(buf), "%s", (rawSpec && rawSpec[0]) ? rawSpec : "东航物流,东方创业");
    TrimString(buf);
    if (strcmp(buf, "figure7") == 0 || buf[0] == '\0') snprintf(buf, sizeof(buf), "东航物流,东方创业");

    int stockList[128], stockCnt = 0, totalMatched = 0;
    int maxPick = (maxStocks > 0 && maxStocks <= 60) ? maxStocks : 12;
    char* token = buf;
    while (token && *token) {
        while (*token == ' ' || *token == ',' || *token == ';') token++;
        if (!*token) break;
        char* nextSep = NULL;
        char* p = token;
        while (*p) {
            if (*p == ',' || *p == ';' || *p == ' ') { *p = '\0'; nextSep = p + 1; break; }
            if ((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBC && (unsigned char)p[2] == 0x8C) { *p = '\0'; nextSep = p + 3; break; }
            if ((unsigned char)p[0] == 0xE3 && (unsigned char)p[1] == 0x80 && (unsigned char)p[2] == 0x81) { *p = '\0'; nextSep = p + 3; break; }
            p++;
        }
        TrimString(token);
        if (token[0]) {
            int vex = LocateVex(G, token);
            if (vex < 0) { char ws[256]; snprintf(ws, sizeof(ws), "%s市", token); vex = LocateVex(G, ws); }
            if (vex < 0) {
                int v;
                for (v = 0; v < G->vexnum; v++) {
                    if (G->vertices[v].entity <= 7 && strstr(G->vertices[v].info, token) != NULL) { vex = v; break; }
                }
            }
            if (vex >= 0) {
                if (*outAnchor < 0) *outAnchor = vex;
                if (G->vertices[vex].entity == 0) {
                    bool dup = false; int k;
                    for (k = 0; k < stockCnt; k++) if (stockList[k] == vex) dup = true;
                    if (!dup && stockCnt < maxPick) { stockList[stockCnt++] = vex; totalMatched++; }
                } else {
                    SubgraphEnsureNode(sb, vex);
                    int rev[512], revCnt = 0;
                    ArcNode* arc = G->vertices[vex].firstarc;
                    while (arc) { if (G->vertices[arc->adjvex].entity == 0 && revCnt < 512) rev[revCnt++] = arc->adjvex; arc = arc->nextarc; }
                    totalMatched += revCnt;
                    int r;
                    for (r = revCnt - 1; r >= 0 && stockCnt < maxPick; r--) {
                        int sv = rev[r]; bool dup = false; int k;
                        for (k = 0; k < stockCnt; k++) if (stockList[k] == sv) dup = true;
                        if (!dup) stockList[stockCnt++] = sv;
                    }
                }
            }
        }
        token = nextSep;
    }
    *outTotal = totalMatched;
    ExpandStocksIntoSubgraph(G, sb, stockList, stockCnt, fullAttrs);
    if (sb->nodeCount == 0) snprintf(outTitle, titleSize, "未在知识图谱中找到匹配“%s”的实体顶点", rawSpec ? rawSpec : "");
    else if (*outAnchor >= 0 && G->vertices[*outAnchor].entity != 0)
        snprintf(outTitle, titleSize, "实体「%s」关联子图（共关联 %d 支股票，当前展示 %d 支）", G->vertices[*outAnchor].info, totalMatched, stockCnt);
    else snprintf(outTitle, titleSize, "股票知识子图（展示 %d 支股票 · %d 个实体顶点 · %d 条关系弧）", stockCnt, sb->nodeCount, sb->edgeCount);
}

/*================ 二、HTTP 工具与统一路由分发 ================*/

static void SendHttpResponse(SOCKET sock, const char* status, const char* contentType, const char* body, size_t len) {
    char hdr[512];
    int hLen = snprintf(hdr, sizeof(hdr),
        "HTTP/1.1 %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %zu\r\n"
        "Cache-Control: no-store\r\n"
        "Access-Control-Allow-Origin: *\r\n"
        "Access-Control-Allow-Headers: Content-Type\r\n"
        "Connection: close\r\n\r\n", status, contentType, len);
    send(sock, hdr, hLen, 0);
    if (body && len > 0) {
        size_t sent = 0;
        while (sent < len) {
            int chunk = (int)((len - sent) > 32768 ? 32768 : (len - sent));
            int n = send(sock, body + sent, chunk, 0);
            if (n <= 0) break;
            sent += (size_t)n;
        }
    }
}

static void ServeStaticFile(SOCKET sock, const char* relPath, const char* contentType) {
    FILE* fp = fopen(relPath, "rb");
    if (!fp) { const char* m = "404 Not Found"; SendHttpResponse(sock, "404 Not Found", "text/plain; charset=utf-8", m, strlen(m)); return; }
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    rewind(fp);
    char* buf = (char*)malloc((size_t)sz + 1);
    if (buf) {
        size_t rd = fread(buf, 1, (size_t)sz, fp);
        SendHttpResponse(sock, "200 OK", contentType, buf, rd);
        free(buf);
    }
    fclose(fp);
}

/* 从 JSON 文本中提取整数值（兼容 "pos":12 或 "pos":"12"） */
static int ExtractJsonIntField(const char* json, const char* fieldName, int defaultVal) {
    char strVal[64] = {0};
    if (ExtractJsonStringField(json, fieldName, strVal, sizeof(strVal), NULL)) {
        return atoi(strVal);
    }
    char keyPat[128];
    snprintf(keyPat, sizeof(keyPat), "\"%s\"", fieldName);
    const char* p = strstr(json, keyPat);
    if (!p) return defaultVal;
    p = strchr(p + strlen(keyPat), ':');
    if (!p) return defaultVal;
    p++;
    while (*p == ' ' || *p == '\t') p++;
    if ((*p >= '0' && *p <= '9') || *p == '-') return atoi(p);
    return defaultVal;
}

static size_t AppendSearchResultJson(const SqList* L, const SearchAlgoResult* r, char* buf, size_t cap, size_t pos) {
    char eName[128], eNote[512];
    JsonEscape(r->algoName, eName, sizeof(eName));
    JsonEscape(r->note, eNote, sizeof(eNote));
    pos += (size_t)snprintf(buf + pos, cap - pos,
        "{\"found\":%s,\"algo_name\":\"%s\",\"asl\":%.2f,\"comparisons\":%d,\"extra_pos\":%d,\"elapsed_us\":%.1f,\"note\":\"%s\",\"matched_count\":%d,\"matches\":[",
        r->found ? "true" : "false", eName, r->asl, r->comparisons, r->extraPos, r->elapsedUs, eNote, r->matchedCount);
    int i;
    for (i = 0; i < r->matchedCount && pos + 8192 < cap; i++) {
        if (i > 0) pos += (size_t)snprintf(buf + pos, cap - pos, ",");
        int idx = r->matchedIndices[i];
        pos = AppendStockJson(&L->elem[idx], idx, false, 0, buf, cap, pos);
    }
    pos += (size_t)snprintf(buf + pos, cap - pos, "]}");
    return pos;
}

static void HandleClient(
    SOCKET sock,
    SqList* L,
    const ALGraph* G,
    LLMConfig* globalCfg,
    int* sessionFocusStockVex
) {
    char* reqBuf = (char*)calloc(1, 131072);
    if (!reqBuf) { closesocket(sock); return; }

    int totalRead = 0, headerEnd = -1, contentLen = 0;
    while (totalRead < 131000) {
        int n = recv(sock, reqBuf + totalRead, 131000 - totalRead, 0);
        if (n <= 0) break;
        totalRead += n;
        reqBuf[totalRead] = '\0';
        if (headerEnd == -1) {
            char* he = strstr(reqBuf, "\r\n\r\n");
            if (he) {
                headerEnd = (int)(he - reqBuf) + 4;
                char* cl = strstr(reqBuf, "Content-Length:");
                if (!cl) cl = strstr(reqBuf, "content-length:");
                if (cl) contentLen = atoi(cl + 15);
            }
        }
        if (headerEnd != -1 && totalRead >= headerEnd + contentLen) break;
    }

    if (totalRead <= 0) { free(reqBuf); closesocket(sock); return; }

    char method[16] = {0}, path[256] = {0};
    sscanf(reqBuf, "%15s %255s", method, path);
    char* qm = strchr(path, '?');
    if (qm) *qm = '\0';
    const char* body = (headerEnd != -1) ? (reqBuf + headerEnd) : "";

    if (strcmp(method, "OPTIONS") == 0) {
        SendHttpResponse(sock, "204 No Content", "text/plain", "", 0);
    } else if (strcmp(method, "GET") == 0 && (strcmp(path, "/") == 0 || strcmp(path, "/index.html") == 0)) {
        ServeStaticFile(sock, "web/index.html", "text/html; charset=utf-8");
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/style.css") == 0) {
        ServeStaticFile(sock, "web/style.css", "text/css; charset=utf-8");
    } else if (strcmp(method, "GET") == 0 && strcmp(path, "/app.js") == 0) {
        ServeStaticFile(sock, "web/app.js", "application/javascript; charset=utf-8");
    }
    /* ---------- 系统总览与状态 ---------- */
    else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/status") == 0) {
        AllAslSummary asl;
        ComputeAll7AslSummary(L, &asl);
        char json[2048], eUrl[512], eModel[256], eFocus[128] = "";
        JsonEscape(globalCfg->baseUrl, eUrl, sizeof(eUrl));
        JsonEscape(globalCfg->model, eModel, sizeof(eModel));
        if (*sessionFocusStockVex >= 0 && *sessionFocusStockVex < G->vexnum) {
            JsonEscape(G->vertices[*sessionFocusStockVex].info, eFocus, sizeof(eFocus));
        }
        snprintf(json, sizeof(json),
            "{\"ok\":true,\"stock_count\":%d,\"vexnum\":%d,\"arcnum\":%d,\"has_key\":%s,\"use_api\":%s,"
            "\"base_url\":\"%s\",\"model\":\"%s\",\"focus_stock\":\"%s\","
            "\"asl\":{\"seq\":%.2f,\"binary\":%.2f,\"bst\":%.2f,\"btree\":%.2f,\"trie\":%.2f,\"hash_open\":%.2f,\"hash_chain\":%.2f}}",
            L->length, G->vexnum, G->arcnum,
            globalCfg->apiKey[0] ? "true" : "false",
            globalCfg->useApi ? "true" : "false",
            eUrl, eModel, eFocus,
            asl.seqAsl, asl.binaryAsl, asl.bstAsl, asl.btreeAsl, asl.trieAsl, asl.hashOpenAsl, asl.hashChainAsl);
        SendHttpResponse(sock, "200 OK", "application/json; charset=utf-8", json, strlen(json));
    }
    /* ---------- 第 1 关：顺序表列表查询 ---------- */
    else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/stocks/list") == 0) {
        char keyword[256] = {0};
        ExtractJsonStringField(body, "keyword", keyword, sizeof(keyword), NULL);
        TrimString(keyword);
        int offset = ExtractJsonIntField(body, "offset", 0);
        int limit = ExtractJsonIntField(body, "limit", 50);
        if (offset < 0) offset = 0;
        if (limit <= 0 || limit > 350) limit = 50;

        size_t cap = 524288;
        char* out = (char*)calloc(1, cap);
        int matched = 0, returned = 0, i;
        size_t pos = 0;
        pos += (size_t)snprintf(out + pos, cap - pos, "{\"ok\":true,\"total_stocks\":%d,\"items\":[", L->length);
        for (i = 1; i <= L->length && pos + 2048 < cap; i++) {
            const stock* s = &L->elem[i];
            if (keyword[0]) {
                if (!strstr(s->indusname, keyword) && !strstr(s->stockcode, keyword) &&
                    !strstr(s->sname, keyword) && !strstr(s->city, keyword) && !strstr(s->briname, keyword)) {
                    continue;
                }
            }
            if (matched >= offset && returned < limit) {
                char eCode[64], eInd[128], eSn[256], eBri[64], eEx[64], eCity[128], eComp[512];
                JsonEscape(s->stockcode, eCode, sizeof(eCode));
                JsonEscape(s->indusname, eInd, sizeof(eInd));
                JsonEscape(s->sname, eSn, sizeof(eSn));
                JsonEscape(s->briname, eBri, sizeof(eBri));
                JsonEscape(s->listexchange, eEx, sizeof(eEx));
                JsonEscape(s->city, eCity, sizeof(eCity));
                JsonEscape(s->wholecompany, eComp, sizeof(eComp));
                pos += (size_t)snprintf(out + pos, cap - pos,
                    "%s{\"pos\":%d,\"stockcode\":\"%s\",\"indusname\":\"%s\",\"sname\":\"%s\","
                    "\"briname\":\"%s\",\"listexchange\":\"%s\",\"city\":\"%s\",\"wholecompany\":\"%s\",\"detail_count\":%d}",
                    (returned > 0 ? "," : ""), i, eCode, eInd, eSn, eBri, eEx, eCity, eComp, s->detail_count);
                returned++;
            }
            matched++;
        }
        pos += (size_t)snprintf(out + pos, cap - pos, "],\"matched\":%d}", matched);
        SendHttpResponse(sock, "200 OK", "application/json; charset=utf-8", out, pos);
        free(out);
    }
    /* ---------- 第 1 关：按顺序表位置 pos 查询完整信息与每日行情 ---------- */
    else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/stocks/detail") == 0) {
        int posIdx = ExtractJsonIntField(body, "pos", 1);
        if (posIdx < 1 || posIdx > L->length) {
            const char* err = "{\"ok\":false,\"message\":\"位序越界，请输入 1 至当前股票总数之间的整数\"}";
            SendHttpResponse(sock, "200 OK", "application/json; charset=utf-8", err, strlen(err));
        } else {
            size_t cap = 524288;
            char* out = (char*)calloc(1, cap);
            size_t pos = 0;
            pos += (size_t)snprintf(out + pos, cap - pos, "{\"ok\":true,\"stock\":");
            pos = AppendStockJson(&L->elem[posIdx], posIdx, true, 120, out, cap, pos);
            pos += (size_t)snprintf(out + pos, cap - pos, "}");
            SendHttpResponse(sock, "200 OK", "application/json; charset=utf-8", out, pos);
            free(out);
        }
    }
    /* ---------- 第 2 关：按股票简称删除并持久化到 new_stocks.txt ---------- */
    else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/stocks/delete") == 0) {
        char name[128] = {0};
        ExtractJsonStringField(body, "indusname", name, sizeof(name), NULL);
        TrimString(name);
        stock deleted;
        if (StockDeleteByName(L, name, &deleted, "new_stocks.txt")) {
            size_t cap = 65536;
            char* out = (char*)calloc(1, cap);
            size_t pos = 0;
            pos += (size_t)snprintf(out + pos, cap - pos, "{\"ok\":true,\"remaining\":%d,\"saved_file\":\"new_stocks.txt\",\"deleted\":", L->length);
            pos = AppendStockJson(&deleted, 0, false, 0, out, cap, pos);
            pos += (size_t)snprintf(out + pos, cap - pos, "}");
            SendHttpResponse(sock, "200 OK", "application/json; charset=utf-8", out, pos);
            free(out);
        } else {
            const char* err = "{\"ok\":false,\"message\":\"删除失败：顺序表中不存在该股票简称\"}";
            SendHttpResponse(sock, "200 OK", "application/json; charset=utf-8", err, strlen(err));
        }
    }
    /* ---------- 第 3 关：按股票简称修改公司全称并持久化到 new_stocks.txt ---------- */
    else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/stocks/modify") == 0) {
        char name[128] = {0}, newComp[256] = {0};
        ExtractJsonStringField(body, "indusname", name, sizeof(name), NULL);
        ExtractJsonStringField(body, "wholecompany", newComp, sizeof(newComp), NULL);
        TrimString(name); TrimString(newComp);
        int outPos = 0;
        if (name[0] && newComp[0] && StockModifyCompany(L, name, newComp, &outPos, "new_stocks.txt")) {
            size_t cap = 65536;
            char* out = (char*)calloc(1, cap);
            size_t pos = 0;
            pos += (size_t)snprintf(out + pos, cap - pos, "{\"ok\":true,\"saved_file\":\"new_stocks.txt\",\"stock\":");
            pos = AppendStockJson(&L->elem[outPos], outPos, false, 0, out, cap, pos);
            pos += (size_t)snprintf(out + pos, cap - pos, "}");
            SendHttpResponse(sock, "200 OK", "application/json; charset=utf-8", out, pos);
            free(out);
        } else {
            const char* err = "{\"ok\":false,\"message\":\"修改失败：未找到该股票简称或新公司全称为空\"}";
            SendHttpResponse(sock, "200 OK", "application/json; charset=utf-8", err, strlen(err));
        }
    }
    /* ---------- 一键恢复原始 stocks.txt 数据 ---------- */
    else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/stocks/reset") == 0) {
        StockLoadAll(L, "stocks.txt", "detail");
        char resp[128];
        snprintf(resp, sizeof(resp), "{\"ok\":true,\"total_stocks\":%d}", L->length);
        SendHttpResponse(sock, "200 OK", "application/json; charset=utf-8", resp, strlen(resp));
    }
    /* ---------- 第 4~10 关：7 种查找策略执行与一键全量对比 ---------- */
    else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/search") == 0) {
        char algo[32] = {0}, query[256] = {0};
        ExtractJsonStringField(body, "algo", algo, sizeof(algo), NULL);
        ExtractJsonStringField(body, "query", query, sizeof(query), NULL);
        TrimString(algo); TrimString(query);
        if (!algo[0]) snprintf(algo, sizeof(algo), "all");

        size_t cap = 524288;
        char* out = (char*)calloc(1, cap);
        size_t pos = 0;
        if (strcmp(algo, "all") == 0) {
            static const char* kAlgos[7] = { "seq", "binary", "bst", "btree", "trie", "hash_open", "hash_chain" };
            pos += (size_t)snprintf(out + pos, cap - pos, "{\"ok\":true,\"mode\":\"all\",\"results\":[");
            int k;
            for (k = 0; k < 7; k++) {
                SearchAlgoResult r;
                RunStockSearchAlgo(L, kAlgos[k], query, &r);
                if (k > 0) pos += (size_t)snprintf(out + pos, cap - pos, ",");
                pos = AppendSearchResultJson(L, &r, out, cap, pos);
            }
            pos += (size_t)snprintf(out + pos, cap - pos, "]}");
        } else {
            SearchAlgoResult r;
            RunStockSearchAlgo(L, algo, query, &r);
            pos += (size_t)snprintf(out + pos, cap - pos, "{\"ok\":true,\"mode\":\"single\",\"result\":");
            pos = AppendSearchResultJson(L, &r, out, cap, pos);
            pos += (size_t)snprintf(out + pos, cap - pos, "}");
        }
        SendHttpResponse(sock, "200 OK", "application/json; charset=utf-8", out, pos);
        free(out);
    }
    /* ---------- 第 11~14 关：排序下拉元数据（日期/城市/行业编码） ---------- */
    else if (strcmp(method, "GET") == 0 && strcmp(path, "/api/sort/meta") == 0) {
        char cities[120][64], brinames[120][32], dates[40][32];
        int cCnt = 0, bCnt = 0, dCnt = 0, i, j;
        for (i = 1; i <= L->length; i++) {
            const stock* s = &L->elem[i];
            if (s->city[0]) {
                bool dup = false;
                for (j = 0; j < cCnt; j++) if (strcmp(cities[j], s->city) == 0) { dup = true; break; }
                if (!dup && cCnt < 120) snprintf(cities[cCnt++], 64, "%s", s->city);
            }
            if (s->briname[0]) {
                bool dup = false;
                for (j = 0; j < bCnt; j++) if (strcmp(brinames[j], s->briname) == 0) { dup = true; break; }
                if (!dup && bCnt < 120) snprintf(brinames[bCnt++], 32, "%s", s->briname);
            }
            if (dCnt == 0 && s->detail_count > 10) {
                int step = s->detail_count > 30 ? s->detail_count / 25 : 1;
                for (j = 0; j < s->detail_count && dCnt < 30; j += step) {
                    snprintf(dates[dCnt++], 32, "%s", s->detail[j].date);
                }
            }
        }
        char* out = (char*)calloc(1, 32768);
        size_t pos = 0;
        pos += (size_t)snprintf(out + pos, 32768 - pos, "{\"ok\":true,\"dates\":[");
        for (i = 0; i < dCnt; i++) pos += (size_t)snprintf(out + pos, 32768 - pos, "%s\"%s\"", i ? "," : "", dates[i]);
        pos += (size_t)snprintf(out + pos, 32768 - pos, "],\"cities\":[");
        for (i = 0; i < cCnt; i++) {
            char ec[128]; JsonEscape(cities[i], ec, sizeof(ec));
            pos += (size_t)snprintf(out + pos, 32768 - pos, "%s\"%s\"", i ? "," : "", ec);
        }
        pos += (size_t)snprintf(out + pos, 32768 - pos, "],\"brinames\":[");
        for (i = 0; i < bCnt; i++) {
            char eb[64]; JsonEscape(brinames[i], eb, sizeof(eb));
            pos += (size_t)snprintf(out + pos, 32768 - pos, "%s\"%s\"", i ? "," : "", eb);
        }
        pos += (size_t)snprintf(out + pos, 32768 - pos, "]}");
        SendHttpResponse(sock, "200 OK", "application/json; charset=utf-8", out, pos);
        free(out);
    }
    /* ---------- 第 11~14 关：执行 4 种排序并返回 KCN / RMN ---------- */
    else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/sort") == 0) {
        char algo[32] = {0}, dateStr[32] = {0}, param[128] = {0};
        ExtractJsonStringField(body, "algo", algo, sizeof(algo), NULL);
        ExtractJsonStringField(body, "date", dateStr, sizeof(dateStr), NULL);
        ExtractJsonStringField(body, "param", param, sizeof(param), NULL);
        TrimString(algo); TrimString(dateStr); TrimString(param);

        static SortAlgoResult res;
        RunStockSortAlgo(L, algo, dateStr, param, &res);

        /* 同步将排序结果持久化写入 sort_result.txt 与 result.txt */
        const char* outFiles[2] = { "sort_result.txt", "result.txt" };
        int fi;
        for (fi = 0; fi < 2; fi++) {
            FILE* fSort = fopen(outFiles[fi], "wb");
            if (fSort) {
                fprintf(fSort, "算法: %s\n", res.algoName);
                fprintf(fSort, "说明: %s\n", res.desc);
                fprintf(fSort, "记录数: %d | KCN=%lld | RMN=%lld | 耗时=%.1f us\n", res.count, res.kcn, res.rmn, res.elapsedUs);
                fprintf(fSort, "------------------------------------------------------------------------\n");
                int idx;
                for (idx = 0; idx < res.count; idx++) {
                    const SortRowItem* it = &res.items[idx];
                    if (strcmp(algo, "merge") == 0) {
                        fprintf(fSort, "%d. 行业:%s | 日期:%s | 当日总成交量:%.3f | 当日总成交额:%.3f\n",
                                idx + 1, it->briname, it->date, it->volume, it->turnover);
                    } else {
                        fprintf(fSort, "%d. %s %s | 行业:%s | 城市:%s | 日期:%s | 成交量:%.3f | 收盘价:%.3f\n",
                                idx + 1, it->stockcode, it->indusname, it->briname, it->city, it->date, it->volume, it->closeprice);
                    }
                }
                fclose(fSort);
            }
        }

        wchar_t wFull[512] = {0};
        char fullSortPath[1024] = "sort_result.txt";
        if (GetFullPathNameW(L"sort_result.txt", 512, wFull, NULL) > 0) {
            WideCharToMultiByte(CP_UTF8, 0, wFull, -1, fullSortPath, (int)sizeof(fullSortPath), NULL, NULL);
        }
        char eSavedPath[2048];
        JsonEscape(fullSortPath, eSavedPath, sizeof(eSavedPath));

        size_t cap = 262144;
        char* out = (char*)calloc(1, cap);
        char eName[128], eDesc[512];
        JsonEscape(res.algoName, eName, sizeof(eName));
        JsonEscape(res.desc, eDesc, sizeof(eDesc));
        size_t pos = 0;
        pos += (size_t)snprintf(out + pos, cap - pos,
            "{\"ok\":true,\"saved_file\":\"%s\",\"algo_name\":\"%s\",\"desc\":\"%s\",\"count\":%d,\"kcn\":%lld,\"rmn\":%lld,\"elapsed_us\":%.1f,\"items\":[",
            eSavedPath, eName, eDesc, res.count, res.kcn, res.rmn, res.elapsedUs);
        int i;
        for (i = 0; i < res.count && pos + 512 < cap; i++) {
            const SortRowItem* it = &res.items[i];
            char eCode[64], eInd[128], eBri[64], eCity[128], eDate[64];
            JsonEscape(it->stockcode, eCode, sizeof(eCode));
            JsonEscape(it->indusname, eInd, sizeof(eInd));
            JsonEscape(it->briname, eBri, sizeof(eBri));
            JsonEscape(it->city, eCity, sizeof(eCity));
            JsonEscape(it->date, eDate, sizeof(eDate));
            pos += (size_t)snprintf(out + pos, cap - pos,
                "%s{\"rank\":%d,\"pos\":%d,\"stockcode\":\"%s\",\"indusname\":\"%s\",\"briname\":\"%s\",\"city\":\"%s\",\"date\":\"%s\",\"volume\":%.3f,\"close\":%.3f,\"turnover\":%.3f}",
                i ? "," : "", i + 1, it->stockPos, eCode, eInd, eBri, eCity, eDate, it->volume, it->closeprice, it->turnover);
        }
        pos += (size_t)snprintf(out + pos, cap - pos, "]}");
        SendHttpResponse(sock, "200 OK", "application/json; charset=utf-8", out, pos);
        free(out);
    }
    /* ---------- 第 17 关：BF 规则实体识别 ---------- */
    else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/ie/entity") == 0) {
        char text[8192] = {0}, rule[256] = {0};
        ExtractJsonStringField(body, "text", text, sizeof(text), NULL);
        ExtractJsonStringField(body, "rule", rule, sizeof(rule), NULL);
        TrimString(rule);
        char results[64][256];
        int cnt = RunBFEntityRecognition(text, rule, results, 64);

        char out[32768];
        size_t pos = 0;
        pos += (size_t)snprintf(out + pos, sizeof(out) - pos, "{\"ok\":true,\"count\":%d,\"entities\":[", cnt);
        int i;
        for (i = 0; i < cnt; i++) {
            char e[512]; JsonEscape(results[i], e, sizeof(e));
            pos += (size_t)snprintf(out + pos, sizeof(out) - pos, "%s\"%s\"", i ? "," : "", e);
        }
        pos += (size_t)snprintf(out + pos, sizeof(out) - pos, "]}");
        SendHttpResponse(sock, "200 OK", "application/json; charset=utf-8", out, pos);
    }
    /* ---------- 第 18 关：BF 规则关系抽取 ---------- */
    else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/ie/relation") == 0) {
        char text[8192] = {0}, e1[256] = {0}, e2[256] = {0};
        ExtractJsonStringField(body, "text", text, sizeof(text), NULL);
        ExtractJsonStringField(body, "entity1", e1, sizeof(e1), NULL);
        ExtractJsonStringField(body, "entity2", e2, sizeof(e2), NULL);
        TrimString(e1); TrimString(e2);
        ExtractedTriple triples[64];
        int cnt = RunBFRelationExtraction(text, e1, e2, triples, 64);

        char out[32768];
        size_t pos = 0;
        pos += (size_t)snprintf(out + pos, sizeof(out) - pos, "{\"ok\":true,\"count\":%d,\"triples\":[", cnt);
        int i;
        for (i = 0; i < cnt; i++) {
            char s1[256], sR[128], s2[512];
            JsonEscape(triples[i].entity1, s1, sizeof(s1));
            JsonEscape(triples[i].relation, sR, sizeof(sR));
            JsonEscape(triples[i].entity2, s2, sizeof(s2));
            pos += (size_t)snprintf(out + pos, sizeof(out) - pos,
                "%s{\"entity1\":\"%s\",\"relation\":\"%s\",\"entity2\":\"%s\"}", i ? "," : "", s1, sR, s2);
        }
        pos += (size_t)snprintf(out + pos, sizeof(out) - pos, "]}");
        SendHttpResponse(sock, "200 OK", "application/json; charset=utf-8", out, pos);
    }
    /* ---------- 第 20 关：知识图谱股票推荐 ---------- */
    else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/kg/recommend") == 0) {
        char ent[256] = {0};
        ExtractJsonStringField(body, "entity", ent, sizeof(ent), NULL);
        TrimString(ent);
        size_t cap = 524288;
        char* out = (char*)calloc(1, cap);
        size_t len = RunKGStockRecommendJson(G, ent, out, cap);
        SendHttpResponse(sock, "200 OK", "application/json; charset=utf-8", out, len);
        free(out);
    }
    /* ---------- 第 19 / 21 关：知识图谱子图探索 + AI 大模型问答 + 配置 ---------- */
    else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/reset_context") == 0) {
        *sessionFocusStockVex = -1;
        const char* r = "{\"ok\":true}";
        SendHttpResponse(sock, "200 OK", "application/json; charset=utf-8", r, strlen(r));
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/config") == 0) {
        char newKey[512] = {0}, newUrl[512] = {0}, newModel[128] = {0}, useApiStr[32] = {0};
        bool hasKey = ExtractJsonStringField(body, "api_key", newKey, sizeof(newKey), NULL);
        ExtractJsonStringField(body, "base_url", newUrl, sizeof(newUrl), NULL);
        ExtractJsonStringField(body, "model", newModel, sizeof(newModel), NULL);
        ExtractJsonStringField(body, "use_api", useApiStr, sizeof(useApiStr), NULL);
        TrimString(newKey); TrimString(newUrl); TrimString(newModel);
        if (hasKey && strcmp(newKey, "__KEEP__") != 0) snprintf(globalCfg->apiKey, sizeof(globalCfg->apiKey), "%s", newKey);
        if (newUrl[0]) { snprintf(globalCfg->baseUrl, sizeof(globalCfg->baseUrl), "%s", newUrl); NormalizeLLMBaseUrl(globalCfg->baseUrl, sizeof(globalCfg->baseUrl)); }
        if (newModel[0]) snprintf(globalCfg->model, sizeof(globalCfg->model), "%s", newModel);
        if (useApiStr[0]) globalCfg->useApi = (strcmp(useApiStr, "true") == 0 || strcmp(useApiStr, "1") == 0);
        SaveLLMConfig(globalCfg, "llm_config.txt");
        const char* r = "{\"ok\":true}";
        SendHttpResponse(sock, "200 OK", "application/json; charset=utf-8", r, strlen(r));
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/subgraph") == 0) {
        char entitySpec[512] = {0}, density[32] = {0}, maxS[32] = {0};
        ExtractJsonStringField(body, "entity", entitySpec, sizeof(entitySpec), NULL);
        ExtractJsonStringField(body, "density", density, sizeof(density), NULL);
        ExtractJsonStringField(body, "max_stocks", maxS, sizeof(maxS), NULL);
        bool fullAttrs = (strcmp(density, "full") == 0);
        int maxStocks = maxS[0] ? atoi(maxS) : (fullAttrs ? 6 : 12);
        static SubgraphBuilder sb;
        int anchorVex = -1, totalStocks = 0;
        char titleDesc[256] = {0};
        BuildSubgraphByEntityQuery(G, entitySpec, fullAttrs, maxStocks, &sb, &anchorVex, &totalStocks, titleDesc, sizeof(titleDesc));
        size_t cap = 524288;
        char* out = (char*)calloc(1, cap);
        size_t pos = 0;
        pos += (size_t)snprintf(out + pos, cap - pos, "{\"ok\":true,\"subgraph\":");
        pos = SerializeSubgraphJson(G, &sb, anchorVex, totalStocks, titleDesc, out, cap, pos);
        pos += (size_t)snprintf(out + pos, cap - pos, "}");
        SendHttpResponse(sock, "200 OK", "application/json; charset=utf-8", out, pos);
        free(out);
    } else if (strcmp(method, "POST") == 0 && strcmp(path, "/api/ask") == 0) {
        char question[1024] = {0}, density[32] = {0};
        ExtractJsonStringField(body, "question", question, sizeof(question), NULL);
        ExtractJsonStringField(body, "density", density, sizeof(density), NULL);
        TrimString(question);

        LLMConfig activeCfg = *globalCfg;
        static KGSearchResult kgRes;
        char* answer = (char*)calloc(1, 65536);
        char modeStr[32] = {0}, warnStr[256] = {0};
        double llmMs = 0.0;
        AnswerStockQuestion(G, &activeCfg, question, sessionFocusStockVex, &kgRes, answer, 65536, modeStr, sizeof(modeStr), warnStr, sizeof(warnStr), &llmMs);

        FILE* f1 = fopen("input.txt", "wb"); if (f1) { fprintf(f1, "%s\n", question); fclose(f1); }
        FILE* f2 = fopen("result.txt", "wb"); if (f2) { fprintf(f2, "%s\n", answer); fclose(f2); }

        static SubgraphBuilder sb;
        bool fullAttrs = (strcmp(density, "full") == 0);
        BuildSubgraphFromQAResult(G, &kgRes, fullAttrs, fullAttrs ? 6 : 12, &sb);

        size_t cap = 786432;
        char* eAns = (char*)calloc(1, 131072);
        char* out = (char*)calloc(1, cap);
        char eSum[1024], eWarn[512], eFocus[128] = "";
        JsonEscape(answer, eAns, 131072);
        JsonEscape(kgRes.querySummary, eSum, sizeof(eSum));
        JsonEscape(warnStr, eWarn, sizeof(eWarn));
        if (*sessionFocusStockVex >= 0 && *sessionFocusStockVex < G->vexnum) JsonEscape(G->vertices[*sessionFocusStockVex].info, eFocus, sizeof(eFocus));

        size_t pos = 0;
        pos += (size_t)snprintf(out + pos, cap - pos,
            "{\"ok\":true,\"mode\":\"%s\",\"matched_stocks\":%d,\"evidence_count\":%d,\"search_ms\":%.2f,\"llm_ms\":%.0f,"
            "\"summary\":\"%s\",\"warn\":\"%s\",\"focus_stock\":\"%s\",\"answer\":\"%s\",\"evidences\":[",
            modeStr, kgRes.matchedStockCount, kgRes.count, kgRes.searchTimeMs, llmMs, eSum, eWarn, eFocus, eAns);
        int i;
        for (i = 0; i < kgRes.count && pos + 2048 < cap - 262144; i++) {
            char eS[256], eA[128], eR[128], eV[4096], eT[64];
            int et = kgRes.items[i].targetEntityType;
            JsonEscape(kgRes.items[i].stockName, eS, sizeof(eS));
            JsonEscape(kgRes.items[i].attrName, eA, sizeof(eA));
            JsonEscape(kgRes.items[i].relName, eR, sizeof(eR));
            JsonEscape(kgRes.items[i].targetVal, eV, sizeof(eV));
            JsonEscape((et >= 0 && et < 10) ? Entity[et] : "属性", eT, sizeof(eT));
            pos += (size_t)snprintf(out + pos, cap - pos,
                "%s{\"id\":%d,\"stock_vex\":%d,\"stock\":\"%s\",\"target_vex\":%d,\"target_type\":%d,\"target_type_name\":\"%s\",\"rel_idx\":%d,\"attr\":\"%s\",\"rel\":\"%s\",\"val\":\"%s\"}",
                i ? "," : "", i + 1, kgRes.items[i].stockVex, eS, kgRes.items[i].targetVex, et, eT, kgRes.items[i].relIdx, eA, eR, eV);
        }
        pos += (size_t)snprintf(out + pos, cap - pos, "],\"subgraph\":");
        pos = SerializeSubgraphJson(G, &sb, kgRes.anchorStockVex, kgRes.matchedStockCount, kgRes.querySummary, out, cap, pos);
        pos += (size_t)snprintf(out + pos, cap - pos, "}");
        SendHttpResponse(sock, "200 OK", "application/json; charset=utf-8", out, pos);
        free(eAns); free(out); free(answer);
    } else {
        const char* m = "404 Not Found";
        SendHttpResponse(sock, "404 Not Found", "text/plain; charset=utf-8", m, strlen(m));
    }

    free(reqBuf);
    closesocket(sock);
}

int main(int argc, char* argv[]) {
    SetConsoleOutputCP(65001);
    SetConsoleCP(65001);

    bool autoOpen = true;
    int preferredPort = 8080;
    int i;
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--no-open") == 0) autoOpen = false;
        else if (strncmp(argv[i], "--port=", 7) == 0) preferredPort = atoi(argv[i] + 7);
    }

    static SqList stockList;
    printf("[1/3] 正在加载 stocks.txt 与 300 支股票每日行情 (detail/) ...\n");
    StockLoadAll(&stockList, "stocks.txt", "detail");
    printf("      顺序表加载完成：共 %d 支股票。\n", stockList.length);

    static ALGraph G;
    InitALGraph(&G);
    printf("[2/3] 正在构建邻接表股票知识图谱 (entity.txt / relation.txt) ...\n");
    CreateAdjList(&G, "entity.txt");
    CreateUDG(&G, "relation.txt");
    printf("      知识图谱构建完成：%d 个实体顶点，%d 条三元组（%d 条双向弧）。\n", G.vexnum, G.arcnum, G.arcnum * 2);

    LLMConfig cfg;
    LoadLLMConfig(&cfg, "llm_config.txt");

    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return 1;

    SOCKET listenSock = INVALID_SOCKET;
    int boundPort = preferredPort;
    int pTry;
    for (pTry = 0; pTry < 10; pTry++) {
        int cand = preferredPort + pTry;
        SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) continue;
        struct sockaddr_in addr;
        memset(&addr, 0, sizeof(addr));
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = inet_addr("127.0.0.1");
        addr.sin_port = htons((u_short)cand);
        if (bind(s, (struct sockaddr*)&addr, sizeof(addr)) != SOCKET_ERROR && listen(s, SOMAXCONN) != SOCKET_ERROR) {
            listenSock = s;
            boundPort = cand;
            break;
        }
        closesocket(s);
    }
    if (listenSock == INVALID_SOCKET) {
        printf("错误：端口 %d ~ %d 均被占用。\n", preferredPort, preferredPort + 9);
        return 1;
    }

    char url[128];
    snprintf(url, sizeof(url), "http://127.0.0.1:%d", boundPort);
    printf("==========================================================================\n");
    printf("  北京林业大学数据结构课设 · 股票信息管理与智能分析一体化 Web 系统\n");
    printf("  覆盖模块：1-3关维护 | 4-10关7种查找 | 11-14关4种排序 | 17-21关图谱与AI问答\n");
    printf("  访问地址：%s\n", url);
    printf("  (按 Ctrl+C 或关闭此窗口即可停止服务)\n");
    printf("==========================================================================\n");

    if (autoOpen) ShellExecuteA(NULL, "open", url, NULL, NULL, SW_SHOWNORMAL);

    int focusVex = -1;
    while (1) {
        SOCKET c = accept(listenSock, NULL, NULL);
        if (c == INVALID_SOCKET) continue;
        HandleClient(c, &stockList, &G, &cfg, &focusVex);
    }

    closesocket(listenSock);
    WSACleanup();
    StockFreeList(&stockList);
    FreeALGraph(&G);
    return 0;
}
