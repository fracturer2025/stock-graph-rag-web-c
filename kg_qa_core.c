#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winhttp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#ifdef _MSC_VER
#pragma execution_character_set("utf-8")
#pragma comment(lib, "winhttp.lib")
#endif

#include "kg_qa_core.h"

/*================ 一、知识图谱邻接表基础定义与构建 ================*/

const char* Relationship[9] = {
    "所属机构", "上市于", "具有行业编码",
    "属于行业大类", "属于行业二级类",
    "位于省份", "位于城市",
    "具有注册地址", "主营业务为"
};

const char* AttrDisplayName[9] = {
    "机构名称", "上市交易所", "行业编码",
    "行业大类", "行业二级类",
    "省份", "城市",
    "注册地址", "主营业务"
};

const char* Entity[10] = {
    "股票简称", "机构", "上市交易所",
    "行业编码", "行业大类", "行业二级类",
    "省份", "城市", "地址", "主营业务"
};

static double GetPerfTimeMs(void) {
    LARGE_INTEGER freq, cnt;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&cnt);
    return (double)cnt.QuadPart * 1000.0 / (double)freq.QuadPart;
}

int LocateEntity(const char* str) {
    int i;
    for (i = 0; i < 10; i++) {
        if (strcmp(str, Entity[i]) == 0) return i;
    }
    return -1;
}

int LocateRelationship(const char* str) {
    int i;
    for (i = 0; i < 9; i++) {
        if (strcmp(str, Relationship[i]) == 0) return i;
    }
    return -1;
}

void InitALGraph(ALGraph* G) {
    G->vexnum = 0;
    G->arcnum = 0;
}

void FreeALGraph(ALGraph* G) {
    int i;
    for (i = 0; i < G->vexnum; i++) {
        free(G->vertices[i].info);
        G->vertices[i].info = NULL;
        ArcNode* p = G->vertices[i].firstarc;
        while (p != NULL) {
            ArcNode* tmp = p;
            p = p->nextarc;
            free(tmp);
        }
        G->vertices[i].firstarc = NULL;
    }
    G->vexnum = 0;
    G->arcnum = 0;
}

void CreateAdjList(ALGraph* G, const char* filename) {
    FILE* pf = fopen(filename, "rb");
    if (pf == NULL) return;

    char line[4096];
    char s1[2048];
    char s2[256];
    int firstLine = 1;

    while (fgets(line, sizeof(line), pf) != NULL) {
        char* p = line;
        if (firstLine) {
            if ((unsigned char)p[0] == 0xEF &&
                (unsigned char)p[1] == 0xBB &&
                (unsigned char)p[2] == 0xBF) {
                p += 3;
            }
            firstLine = 0;
        }
        if (sscanf(p, "%2047s %255s", s1, s2) == 2) {
            if (G->vexnum >= MVNum) break;
            size_t len = strlen(s1);
            G->vertices[G->vexnum].info = (char*)malloc(len + 1);
            memcpy(G->vertices[G->vexnum].info, s1, len + 1);
            G->vertices[G->vexnum].entity = LocateEntity(s2);
            G->vertices[G->vexnum].firstarc = NULL;
            G->vexnum++;
        }
    }
    fclose(pf);
}

int LocateVex(const ALGraph* G, const char* str) {
    int i;
    for (i = 0; i < G->vexnum; i++) {
        if (strcmp(G->vertices[i].info, str) == 0) return i;
    }
    return -1;
}

void CreateUDG(ALGraph* G, const char* filename) {
    FILE* pf = fopen(filename, "rb");
    if (pf == NULL) return;

    char line[4096];
    char v1[1024];
    char v2[256];
    char v3[2048];
    int firstLine = 1;

    while (fgets(line, sizeof(line), pf) != NULL) {
        char* p = line;
        if (firstLine) {
            if ((unsigned char)p[0] == 0xEF &&
                (unsigned char)p[1] == 0xBB &&
                (unsigned char)p[2] == 0xBF) {
                p += 3;
            }
            firstLine = 0;
        }
        if (sscanf(p, "%1023s %255s %2047s", v1, v2, v3) != 3) continue;

        int i = LocateVex(G, v1);
        int j = LocateVex(G, v3);
        int rel = LocateRelationship(v2);
        if (i == -1 || j == -1 || rel == -1) continue;

        /* 头插法建立正向边与反向边（无向知识图谱双向遍历支持） */
        ArcNode* p1 = (ArcNode*)malloc(sizeof(ArcNode));
        p1->adjvex = j;
        p1->relationship = rel;
        p1->nextarc = G->vertices[i].firstarc;
        G->vertices[i].firstarc = p1;

        ArcNode* p2 = (ArcNode*)malloc(sizeof(ArcNode));
        p2->adjvex = i;
        p2->relationship = rel;
        p2->nextarc = G->vertices[j].firstarc;
        G->vertices[j].firstarc = p2;

        G->arcnum++;
    }
    fclose(pf);
}

/*================ 二、自然语言语义分析与 Graph-RAG 子图检索引擎 ================*/

void TrimString(char* s) {
    if (s == NULL) return;
    int len = (int)strlen(s);
    while (len > 0 && (s[len - 1] == '\r' || s[len - 1] == '\n' || s[len - 1] == ' ' || s[len - 1] == '\t')) {
        s[--len] = '\0';
    }
    int start = 0;
    while (s[start] == ' ' || s[start] == '\t') start++;
    if (start > 0) memmove(s, s + start, (size_t)(len - start + 1));
}

static void RemoveAllOccurrences(char* buf, const char* phrase) {
    if (!buf || !phrase || phrase[0] == '\0') return;
    size_t plen = strlen(phrase);
    char* p;
    while ((p = strstr(buf, phrase)) != NULL) {
        memmove(p, p + plen, strlen(p + plen) + 1);
    }
}

/* 大小写不敏感查找 ASCII 行业编码（如 c40 / C40），并检查前后不是字母数字防止误匹配 */
static const char* FindIndustryCodeToken(const char* text, const char* code) {
    size_t clen = strlen(code);
    size_t tlen = strlen(text);
    size_t i, k;
    if (clen == 0 || clen > tlen) return NULL;
    for (i = 0; i + clen <= tlen; i++) {
        bool match = true;
        for (k = 0; k < clen; k++) {
            if (toupper((unsigned char)text[i + k]) != toupper((unsigned char)code[k])) {
                match = false;
                break;
            }
        }
        if (!match) continue;
        if (i > 0 && isalnum((unsigned char)text[i - 1])) continue;
        if (i + clen < tlen && isalnum((unsigned char)text[i + clen])) continue;
        return text + i;
    }
    return NULL;
}

/* 识别用户问题中重点追问的关系属性掩码 */
static bool DetectAskedRelations(const char* question, bool askRel[9]) {
    int i;
    bool any = false;
    for (i = 0; i < 9; i++) askRel[i] = false;

    if (strstr(question, "机构") || strstr(question, "全称") || strstr(question, "哪家公司") || strstr(question, "所属公司") || strstr(question, "公司名")) {
        askRel[0] = true; any = true;
    }
    if (strstr(question, "交易所") || strstr(question, "上市") || strstr(question, "板块") || strstr(question, "在哪个所")) {
        askRel[1] = true; any = true;
    }
    if (strstr(question, "行业编码") || strstr(question, "编码") || strstr(question, "分类代码")) {
        askRel[2] = true; any = true;
    }
    if (strstr(question, "行业大类") || strstr(question, "一级门类") || strstr(question, "门类")) {
        askRel[3] = true; any = true;
    }
    if (strstr(question, "行业二级类") || strstr(question, "二级门类") || strstr(question, "细分行业") || strstr(question, "二级类")) {
        askRel[4] = true; any = true;
    }
    if (!askRel[2] && !askRel[3] && !askRel[4] && strstr(question, "行业")) {
        askRel[2] = askRel[3] = askRel[4] = true; any = true;
    }
    if (strstr(question, "省份") || strstr(question, "哪个省") || strstr(question, "所在省")) {
        askRel[5] = true; any = true;
    }
    if (strstr(question, "城市") || strstr(question, "哪个市") || strstr(question, "所在市")) {
        askRel[6] = true; any = true;
    }
    if (strstr(question, "地址") || strstr(question, "注册地") || strstr(question, "坐落") || strstr(question, "总部") || strstr(question, "办公地")) {
        askRel[7] = true; any = true;
    }
    if (!askRel[5] && !askRel[6] && !askRel[7] &&
        (strstr(question, "哪里") || strstr(question, "哪儿") || strstr(question, "地区") || strstr(question, "所在地") || strstr(question, "位置"))) {
        askRel[5] = askRel[6] = askRel[7] = true; any = true;
    }
    if (strstr(question, "主营") || strstr(question, "业务") || strstr(question, "做什么") ||
        strstr(question, "干什么") || strstr(question, "产品") || strstr(question, "经营") || strstr(question, "研发")) {
        askRel[8] = true; any = true;
    }
    return any;
}

/* 检测用户是否在询问“二跳同质关联/同行推荐”（如：和乐鑫科技同行业的股票有哪些？） */
static int DetectPeerHopRelation(const char* question) {
    if (strstr(question, "同行业编码") || strstr(question, "同一行业编码") || strstr(question, "相同行业编码")) return 2;
    if (strstr(question, "同行业大类") || strstr(question, "同一门类")) return 3;
    if (strstr(question, "同行业") || strstr(question, "同一行业") || strstr(question, "同行") ||
        strstr(question, "类似股票") || strstr(question, "相似股票") || strstr(question, "同类股票")) return 4;
    if (strstr(question, "同省") || strstr(question, "同一省份") || strstr(question, "相同省份")) return 5;
    if (strstr(question, "同城") || strstr(question, "同一城市") || strstr(question, "同一个城市") || strstr(question, "同地区")) return 6;
    if (strstr(question, "同一交易所") || strstr(question, "同交易所")) return 1;
    return -1;
}

static bool DetectCountQuestion(const char* question) {
    return strstr(question, "多少") != NULL ||
           strstr(question, "几支") != NULL ||
           strstr(question, "几只") != NULL ||
           strstr(question, "几家") != NULL ||
           strstr(question, "几个") != NULL ||
           strstr(question, "数量") != NULL ||
           strstr(question, "总共有") != NULL;
}

static bool DetectCoreferencePronoun(const char* question) {
    return strstr(question, "它") != NULL ||
           strstr(question, "该公司") != NULL ||
           strstr(question, "这家公司") != NULL ||
           strstr(question, "这支股票") != NULL ||
           strstr(question, "这只股票") != NULL ||
           strstr(question, "该股票") != NULL ||
           strstr(question, "其主营") != NULL ||
           strstr(question, "其地址") != NULL ||
           strstr(question, "其所属") != NULL;
}

static void AddEvidence(
    KGSearchResult* res,
    int stockVex,
    const char* stockName,
    int targetVex,
    int targetEntityType,
    int relIdx,
    const char* targetVal
) {
    int i;
    if (res->count >= MAX_EVIDENCE) return;
    for (i = 0; i < res->count; i++) {
        if (res->items[i].stockVex == stockVex &&
            res->items[i].relIdx == relIdx &&
            strcmp(res->items[i].targetVal, targetVal) == 0) {
            return;
        }
    }
    EvidenceTriple* item = &res->items[res->count++];
    item->stockVex = stockVex;
    snprintf(item->stockName, sizeof(item->stockName), "%s", stockName);
    item->targetVex = targetVex;
    item->targetEntityType = targetEntityType;
    item->relIdx = relIdx;
    snprintf(item->attrName, sizeof(item->attrName), "%s", AttrDisplayName[relIdx]);
    snprintf(item->relName, sizeof(item->relName), "%s", Relationship[relIdx]);
    snprintf(item->targetVal, sizeof(item->targetVal), "%s", targetVal);
}

/* 判断某支股票是否包含指定业务/地址/机构关键词 */
static bool StockMatchesKeyword(const ALGraph* G, int stockVex, const char* kw, int* hitRelOut, int* hitTargetVexOut) {
    ArcNode* arc = G->vertices[stockVex].firstarc;
    while (arc != NULL) {
        int r = arc->relationship;
        /* 在主营业务(8)、行业二级类(4)、行业大类(3)、注册地址(7)、所属机构(0) 中匹配关键词 */
        if (r == 8 || r == 4 || r == 3 || r == 7 || r == 0) {
            const char* info = G->vertices[arc->adjvex].info;
            if (strstr(info, kw) != NULL) {
                if (hitRelOut) *hitRelOut = r;
                if (hitTargetVexOut) *hitTargetVexOut = arc->adjvex;
                return true;
            }
        }
        arc = arc->nextarc;
    }
    return false;
}

void SearchKnowledgeGraphForQA(
    const ALGraph* G,
    const char* rawQuestion,
    int lastFocusStockVex,
    KGSearchResult* res
) {
    double t0 = GetPerfTimeMs();
    memset(res, 0, sizeof(KGSearchResult));
    res->anchorStockVex = -1;
    res->kind = QA_QUERY_NONE;
    if (G == NULL || rawQuestion == NULL) return;

    char question[2048];
    snprintf(question, sizeof(question), "%s", rawQuestion);
    TrimString(question);
    if (question[0] == '\0') return;

    res->isCountQuestion = DetectCountQuestion(question);

    /* 1. 交易所与常见金融简称归一扩展 */
    char normQ[2560];
    snprintf(normQ, sizeof(normQ), "%s", question);
    if ((strstr(question, "上海证券交易所") || strstr(question, "沪市") || strstr(question, "科创板")) && !strstr(question, "上交所")) {
        strcat(normQ, " 上交所");
    }
    if ((strstr(question, "深圳证券交易所") || strstr(question, "深市") || strstr(question, "创业板")) && !strstr(question, "深交所")) {
        strcat(normQ, " 深交所");
    }
    if (strstr(question, "北京证券交易所") && !strstr(question, "北交所")) {
        strcat(normQ, " 北交所");
    }

    /* 2. 全扫描顶点表（类型 0~7）收集所有候选跨度（含城市无“市”简称匹配，如“深圳”->“深圳市”） */
    typedef struct {
        int vex;
        int entityType;
        int start;
        int end;
        int len;
    } RawMatch;

    RawMatch rawMatches[512];
    int rawCnt = 0;
    int v;

    for (v = 0; v < G->vexnum && rawCnt < 500; v++) {
        int et = G->vertices[v].entity;
        if (et < 0 || et > 7) continue;
        const char* info = G->vertices[v].info;
        int infoLen = (int)strlen(info);
        if (infoLen < 2) continue;

        if (et == 3) {
            /* 行业编码（如 C40 / c40）采用边界安全 + 大小写不敏感匹配 */
            const char* pCode = FindIndustryCodeToken(normQ, info);
            if (pCode != NULL) {
                rawMatches[rawCnt].vex = v;
                rawMatches[rawCnt].entityType = et;
                rawMatches[rawCnt].start = (int)(pCode - normQ);
                rawMatches[rawCnt].len = infoLen;
                rawMatches[rawCnt].end = rawMatches[rawCnt].start + infoLen;
                rawCnt++;
            }
            continue;
        }

        /* 扫描该实体在问题中的所有出现位置 */
        const char* searchBase = normQ;
        const char* pos;
        bool matchedExact = false;
        while ((pos = strstr(searchBase, info)) != NULL && rawCnt < 500) {
            rawMatches[rawCnt].vex = v;
            rawMatches[rawCnt].entityType = et;
            rawMatches[rawCnt].start = (int)(pos - normQ);
            rawMatches[rawCnt].len = infoLen;
            rawMatches[rawCnt].end = rawMatches[rawCnt].start + infoLen;
            rawCnt++;
            matchedExact = true;
            searchBase = pos + infoLen;
        }

        /* 若为城市（如“深圳市”、“杭州市”、“苏州市”）且未命中带“市”全称，自动尝试去掉末尾“市”（3字节）匹配简称 */
        if (!matchedExact && et == 7 && infoLen >= 9 && strcmp(info + infoLen - 3, "市") == 0) {
            char cityStem[128];
            int stemLen = infoLen - 3;
            if (stemLen < (int)sizeof(cityStem)) {
                memcpy(cityStem, info, (size_t)stemLen);
                cityStem[stemLen] = '\0';
                /* 避开直辖市与省份重名（北京/上海/天津/重庆本身已在省份顶点中） */
                if (strcmp(cityStem, "北京") != 0 && strcmp(cityStem, "上海") != 0 &&
                    strcmp(cityStem, "天津") != 0 && strcmp(cityStem, "重庆") != 0) {
                    pos = strstr(normQ, cityStem);
                    if (pos != NULL && rawCnt < 500) {
                        rawMatches[rawCnt].vex = v;
                        rawMatches[rawCnt].entityType = et;
                        rawMatches[rawCnt].start = (int)(pos - normQ);
                        rawMatches[rawCnt].len = stemLen;
                        rawMatches[rawCnt].end = rawMatches[rawCnt].start + stemLen;
                        rawCnt++;
                    }
                }
            }
        }
    }

    /* 3. 最长跨度覆盖消歧（例如“北京市”[0,9) 自动剔除“北京”[0,6)；“上海电影”[0,12) 自动剔除“上海”[0,6)） */
    int matchedStocks[64];
    int stockCnt = 0;
    int matchedFilters[128];
    int filterCnt = 0;

    int a, b;
    for (a = 0; a < rawCnt; a++) {
        bool coveredByLonger = false;
        for (b = 0; b < rawCnt; b++) {
            if (a == b) continue;
            if (rawMatches[b].start <= rawMatches[a].start &&
                rawMatches[a].end <= rawMatches[b].end &&
                rawMatches[b].len > rawMatches[a].len) {
                coveredByLonger = true;
                break;
            }
        }
        if (coveredByLonger) continue;

        /* 去重加入 matchedStocks 或 matchedFilters */
        if (rawMatches[a].entityType == 0) {
            bool dup = false;
            for (b = 0; b < stockCnt; b++) if (matchedStocks[b] == rawMatches[a].vex) dup = true;
            if (!dup && stockCnt < 64) matchedStocks[stockCnt++] = rawMatches[a].vex;
        } else {
            bool dup = false;
            for (b = 0; b < filterCnt; b++) if (matchedFilters[b] == rawMatches[a].vex) dup = true;
            if (!dup && filterCnt < 128) matchedFilters[filterCnt++] = rawMatches[a].vex;
        }
    }

    bool askRel[9];
    bool hasSpecificAskRel = DetectAskedRelations(question, askRel);
    int peerHopRel = DetectPeerHopRelation(question);

    /* 4. 残余业务/地址领域关键词提取（先计算残余词，避免将“不存在公司的主营业务”误判为多轮追问！） */
    char residualKw[512];
    snprintf(residualKw, sizeof(residualKw), "%s", question);
    /* 先剥除已识别出的股票与筛选实体文本（包括去掉“市”的城市简称与带“省”后缀） */
    for (a = 0; a < stockCnt; a++) RemoveAllOccurrences(residualKw, G->vertices[matchedStocks[a]].info);
    for (a = 0; a < filterCnt; a++) {
        const char* fInfo = G->vertices[matchedFilters[a]].info;
        RemoveAllOccurrences(residualKw, fInfo);
        size_t flen = strlen(fInfo);
        if (flen >= 9 && strcmp(fInfo + flen - 3, "市") == 0) {
            char stem[128];
            memcpy(stem, fInfo, flen - 3);
            stem[flen - 3] = '\0';
            RemoveAllOccurrences(residualKw, stem);
        }
    }
    const char* stopWords[] = {
        "上海证券交易所", "深圳证券交易所", "北京证券交易所", "上交所", "深交所", "北交所",
        "沪市", "深市", "科创板", "创业板",
        "请问一下", "请问", "帮我查一下", "帮我找一下", "帮我查询", "帮我看看", "我想知道", "查询", "查找",
        "股票知识图谱中", "在知识图谱里", "知识图谱中", "知识图谱里", "图谱中",
        "主营业务包含", "主营业务涉及", "主营业务包括", "主营业务是", "主营业务为", "主营业务", "主营",
        "注册地址在", "注册地在", "办公地址在", "地址包含", "注册地址", "地址在", "地址在哪", "在哪里", "在哪",
        "所属机构", "行业编码为", "行业编码是", "行业编码", "行业大类", "行业二级类",
        "在哪个交易所上市", "哪个交易所", "哪个城市", "哪个省", "上市的股票", "上市的公司", "上市于", "上市",
        "位于", "坐落于", "地处", "来自", "属于", "从事", "专注于", "主做", "研发", "生产", "销售",
        "相关的股票", "有关的股票", "相关的公司", "领域的股票", "概念股", "概念的股票",
        "的股票有哪些", "有哪些股票", "有哪些上市公司", "有哪些公司", "有哪些企业",
        "的上市公司", "的股票", "的公司", "的企业",
        "一共有多少支", "共有多少支", "有多少支", "有多少只", "有多少家", "有几支", "有几只", "有几家",
        "有哪些", "有哪几只", "有哪几支", "有哪几家", "是什么", "是哪些", "有什么", "是哪家", "有吗",
        "行业", "产业", "领域", "业务", "相关", "有关", "方向", "板块", "概念", "股票", "公司",
        "省", "市", "在", "做", "的", "呢", "吗", "呀", "啊",
        "？", "?", "。", "！", "!", "、", "，", ",", "：", ":", "“", "”", "\"", "'", " "
    };
    for (a = 0; a < (int)(sizeof(stopWords) / sizeof(stopWords[0])); a++) {
        RemoveAllOccurrences(residualKw, stopWords[a]);
    }
    TrimString(residualKw);
    bool hasValidKw = ((int)strlen(residualKw) >= 6) ||
                      ((int)strlen(residualKw) >= 2 && (unsigned char)residualKw[0] < 128);

    /* 5. 多轮对话指代消解（严格约束）：
     *    仅当未命中任何实体、且（显式包含指代词“它/该公司” 或 去掉停用词后无新未知实体 residualKw 为空）时才继承焦点股票！
     *    这样问“腾讯的主营业务是什么？”时 residualKw="腾讯" 非空，绝不会误继承上一轮的乐鑫科技。 */
    if (stockCnt == 0 && filterCnt == 0 && lastFocusStockVex >= 0 && lastFocusStockVex < G->vexnum) {
        if (DetectCoreferencePronoun(question) || (hasSpecificAskRel && residualKw[0] == '\0')) {
            matchedStocks[stockCnt++] = lastFocusStockVex;
        }
    }

    /* 判断用户是否是在按业务/行业筛选股票列表（如“做芯片的股票有哪些？”），而非追问某个不存在公司的单个属性（如“华为的主营业务是什么？”） */
    bool isListOrDomainSearch =
        strstr(question, "有哪些") != NULL || strstr(question, "哪几") != NULL ||
        strstr(question, "多少") != NULL || strstr(question, "几支") != NULL ||
        strstr(question, "几家") != NULL || strstr(question, "相关") != NULL ||
        strstr(question, "领域") != NULL || strstr(question, "概念") != NULL ||
        strstr(question, "从事") != NULL || strstr(question, "做") != NULL ||
        strstr(question, "包含") != NULL || strstr(question, "涉及") != NULL;

    /* 若仍无实体命中，仅当用户是在做行业/业务关键词筛选（而非单公司属性提问）时，才在行业/主营业务中做子串检索 */
    if (stockCnt == 0 && filterCnt == 0 && hasValidKw && (isListOrDomainSearch || !hasSpecificAskRel)) {
        /* 优先检查是否匹配行业大类(4)或行业二级类(5)（例如搜“医药”命中“医药制造业”、搜“软件”命中“软件和信息技术服务业”） */
        for (v = 0; v < G->vexnum && filterCnt < 128; v++) {
            int et = G->vertices[v].entity;
            if (et == 4 || et == 5) {
                if (strstr(G->vertices[v].info, residualKw) != NULL) {
                    matchedFilters[filterCnt++] = v;
                }
            }
        }
        /* 若未命中标准行业类名，则在主营业务(9)、地址(8) 中检索（不再模糊匹配机构名，防止未知公司误命中） */
        if (filterCnt == 0 && isListOrDomainSearch) {
            for (v = 0; v < G->vexnum && filterCnt < 256; v++) {
                int et = G->vertices[v].entity;
                if (et == 8 || et == 9) {
                    if (strstr(G->vertices[v].info, residualKw) != NULL) {
                        matchedFilters[filterCnt++] = v;
                    }
                }
            }
        }
        if (filterCnt > 0) {
            snprintf(res->querySummary, sizeof(res->querySummary), "关联信息包含“%s”", residualKw);
            hasValidKw = false; /* 已直接转为主过滤器，无需二次过滤 */
        }
    }

    if (stockCnt == 0 && filterCnt == 0) {
        res->searchTimeMs = GetPerfTimeMs() - t0;
        return;
    }

    /* ==================== 分支 A：二跳（2-Hop）同行/同地区关联股票挖掘推荐 ==================== */
    if (stockCnt >= 1 && peerHopRel != -1) {
        int anchorVex = matchedStocks[0];
        const char* anchorName = G->vertices[anchorVex].info;
        res->anchorStockVex = anchorVex;
        res->kind = QA_QUERY_PEER_2HOP;

        /* 第 1 跳：从锚点股票出发，找到其对应关系（如行业二级类 rel=4 / 城市 rel=6）的属性顶点 attrVex */
        int attrVex = -1;
        ArcNode* arc = G->vertices[anchorVex].firstarc;
        while (arc != NULL) {
            if (arc->relationship == peerHopRel) {
                attrVex = arc->adjvex;
                break;
            }
            arc = arc->nextarc;
        }
        if (attrVex != -1) {
            const char* attrVal = G->vertices[attrVex].info;
            int attrType = G->vertices[attrVex].entity;
            snprintf(res->querySummary, sizeof(res->querySummary),
                     "与“%s”具有相同%s（%s）", anchorName, AttrDisplayName[peerHopRel], attrVal);

            /* 先放入锚点股票自身的三元组作为基准依据 [1] */
            AddEvidence(res, anchorVex, anchorName, attrVex, attrType, peerHopRel, attrVal);

            /* 第 2 跳：从共享属性顶点 attrVex 反向遍历其邻接表（倒序还原文件顺序），收集所有同属性兄弟股票 */
            int peerStocks[512];
            int peerCnt = 0;
            ArcNode* pArc = G->vertices[attrVex].firstarc;
            while (pArc != NULL && peerCnt < 512) {
                if (G->vertices[pArc->adjvex].entity == 0 && pArc->adjvex != anchorVex) {
                    peerStocks[peerCnt++] = pArc->adjvex;
                }
                pArc = pArc->nextarc;
            }
            res->matchedStockCount = peerCnt;
            for (a = peerCnt - 1; a >= 0; a--) {
                int pv = peerStocks[a];
                AddEvidence(res, pv, G->vertices[pv].info, attrVex, attrType, peerHopRel, attrVal);
            }
            res->searchTimeMs = GetPerfTimeMs() - t0;
            return;
        }
    }

    /* ==================== 分支 B：指定单支或多支股票的属性精准问答 / 多股对比 ==================== */
    if (stockCnt > 0) {
        res->kind = QA_QUERY_SINGLE_STOCK;
        res->matchedStockCount = stockCnt;
        res->anchorStockVex = matchedStocks[0];

        if (stockCnt == 1) {
            snprintf(res->querySummary, sizeof(res->querySummary), "股票“%s”", G->vertices[matchedStocks[0]].info);
        } else {
            size_t spos = (size_t)snprintf(res->querySummary, sizeof(res->querySummary), "股票");
            for (a = 0; a < stockCnt && spos + 64 < sizeof(res->querySummary); a++) {
                spos += (size_t)snprintf(res->querySummary + spos, sizeof(res->querySummary) - spos,
                                         "%s“%s”", (a > 0 ? "、" : ""), G->vertices[matchedStocks[a]].info);
            }
        }

        for (a = 0; a < stockCnt; a++) {
            int sv = matchedStocks[a];
            const char* sName = G->vertices[sv].info;
            int rel;
            for (rel = 8; rel >= 0; rel--) {
                if (hasSpecificAskRel && !askRel[rel]) continue;
                ArcNode* arc = G->vertices[sv].firstarc;
                while (arc != NULL) {
                    if (arc->relationship == rel) {
                        AddEvidence(res, sv, sName, arc->adjvex, G->vertices[arc->adjvex].entity,
                                    rel, G->vertices[arc->adjvex].info);
                        break;
                    }
                    arc = arc->nextarc;
                }
            }
        }
        res->searchTimeMs = GetPerfTimeMs() - t0;
        return;
    }

    /* ==================== 分支 C：按地区/行业/交易所 + 业务关键词多维交集筛选股票 ==================== */
    res->kind = QA_QUERY_FILTER_LIST;
    bool activeType[10] = {false};
    int activeTypeCount = 0;
    for (a = 0; a < filterCnt; a++) {
        int et = G->vertices[matchedFilters[a]].entity;
        if (et >= 1 && et <= 9 && !activeType[et]) {
            activeType[et] = true;
            activeTypeCount++;
        }
    }

    /* 若同时命中了同一地区的省份与城市（如“上海的上海市”），两者均在各自类别计 1 次，求 AND 交集 */
    int* stockHitTypes = (int*)calloc((size_t)G->vexnum, sizeof(int));
    int et;
    for (et = 1; et <= 9; et++) {
        if (!activeType[et]) continue;
        bool* hitThisType = (bool*)calloc((size_t)G->vexnum, sizeof(bool));
        for (a = 0; a < filterCnt; a++) {
            int fv = matchedFilters[a];
            if (G->vertices[fv].entity != et) continue;
            ArcNode* arc = G->vertices[fv].firstarc;
            while (arc != NULL) {
                if (G->vertices[arc->adjvex].entity == 0) {
                    hitThisType[arc->adjvex] = true;
                }
                arc = arc->nextarc;
            }
        }
        for (v = 0; v < G->vexnum; v++) {
            if (hitThisType[v]) stockHitTypes[v]++;
        }
        free(hitThisType);
    }

    int finalStocks[512];
    int* kwRelMap = (int*)malloc(512 * sizeof(int));
    int* kwTargetMap = (int*)malloc(512 * sizeof(int));
    int finalStockCnt = 0;

    for (v = 0; v < G->vexnum && finalStockCnt < 512; v++) {
        if (G->vertices[v].entity == 0 && stockHitTypes[v] == activeTypeCount) {
            int kwRel = -1, kwTv = -1;
            if (hasValidKw) {
                if (!StockMatchesKeyword(G, v, residualKw, &kwRel, &kwTv)) {
                    continue; /* 叠加业务/地址残余关键词交集过滤（如“上海市做芯片的股票”） */
                }
            }
            kwRelMap[finalStockCnt] = kwRel;
            kwTargetMap[finalStockCnt] = kwTv;
            finalStocks[finalStockCnt++] = v;
        }
    }
    free(stockHitTypes);

    /* 构造精准查询摘要（兼容多条件与附加关键词，完全贴合任务书图 8 表述风格） */
    if (res->querySummary[0] == '\0' && filterCnt > 0) {
        size_t qpos = 0;
        bool usedType[10] = {false};
        for (a = 0; a < filterCnt && qpos + 96 < sizeof(res->querySummary); a++) {
            int fv = matchedFilters[a];
            int fet = G->vertices[fv].entity;
            if (usedType[fet]) continue;
            usedType[fet] = true;
            qpos += (size_t)snprintf(res->querySummary + qpos, sizeof(res->querySummary) - qpos,
                                     "%s“%s”字段明确为“%s”",
                                     (qpos > 0 ? "且" : ""), Entity[fet], G->vertices[fv].info);
        }
        if (hasValidKw && qpos + 64 < sizeof(res->querySummary)) {
            snprintf(res->querySummary + qpos, sizeof(res->querySummary) - qpos,
                     "且业务/地址包含“%s”", residualKw);
        }
    }

    res->matchedStockCount = finalStockCnt;
    if (finalStockCnt == 1) {
        res->anchorStockVex = finalStocks[0];
    }
    if (finalStockCnt == 0) {
        free(kwRelMap);
        free(kwTargetMap);
        res->kind = QA_QUERY_NONE;
        res->searchTimeMs = GetPerfTimeMs() - t0;
        return;
    }

    bool* isFilterVex = (bool*)calloc((size_t)G->vexnum, sizeof(bool));
    for (a = 0; a < filterCnt; a++) isFilterVex[matchedFilters[a]] = true;

    for (a = 0; a < finalStockCnt; a++) {
        int sv = finalStocks[a];
        const char* sName = G->vertices[sv].info;

        /* 收集命中的过滤属性边 */
        ArcNode* arc = G->vertices[sv].firstarc;
        while (arc != NULL) {
            if (isFilterVex[arc->adjvex]) {
                AddEvidence(res, sv, sName, arc->adjvex, G->vertices[arc->adjvex].entity,
                            arc->relationship, G->vertices[arc->adjvex].info);
            }
            arc = arc->nextarc;
        }

        /* 若叠加了残余业务关键词，把命中的那条业务/行业三元组也加入证据链 */
        if (kwRelMap[a] != -1 && kwTargetMap[a] != -1) {
            AddEvidence(res, sv, sName, kwTargetMap[a], G->vertices[kwTargetMap[a]].entity,
                        kwRelMap[a], G->vertices[kwTargetMap[a]].info);
        }

        /* 若用户同时点名询问了某属性（如“北京市的股票主营业务分别是什么”）或命中股票较少，补充核心属性 */
        if (hasSpecificAskRel) {
            int rel;
            for (rel = 8; rel >= 0; rel--) {
                if (!askRel[rel]) continue;
                arc = G->vertices[sv].firstarc;
                while (arc != NULL) {
                    if (arc->relationship == rel) {
                        AddEvidence(res, sv, sName, arc->adjvex, G->vertices[arc->adjvex].entity,
                                    rel, G->vertices[arc->adjvex].info);
                        break;
                    }
                    arc = arc->nextarc;
                }
            }
        } else if (finalStockCnt <= 6) {
            const int extraRels[] = {1, 4, 8};
            int rIdx;
            for (rIdx = 0; rIdx < 3; rIdx++) {
                int rel = extraRels[rIdx];
                arc = G->vertices[sv].firstarc;
                while (arc != NULL) {
                    if (arc->relationship == rel) {
                        AddEvidence(res, sv, sName, arc->adjvex, G->vertices[arc->adjvex].entity,
                                    rel, G->vertices[arc->adjvex].info);
                        break;
                    }
                    arc = arc->nextarc;
                }
            }
        }
    }

    free(isFilterVex);
    free(kwRelMap);
    free(kwTargetMap);
    res->searchTimeMs = GetPerfTimeMs() - t0;
}

/*================ 三、大模型 URL 智能补全、WinHTTP 调用与本地生成引擎 ================*/

/* 自动将用户简写的域名（如 https://api.deepseek.com）补全为完整 OpenAI 兼容端点路径 */
void NormalizeLLMBaseUrl(char* urlBuf, size_t bufSize) {
    if (!urlBuf || urlBuf[0] == '\0') return;
    TrimString(urlBuf);
    size_t len = strlen(urlBuf);
    while (len > 0 && urlBuf[len - 1] == '/') {
        urlBuf[--len] = '\0';
    }
    if (strstr(urlBuf, "/chat/completions") != NULL) {
        return;
    }
    if (len >= 3 && strcmp(urlBuf + len - 3, "/v1") == 0) {
        snprintf(urlBuf + len, bufSize - len, "/chat/completions");
    } else if (len >= 3 && strcmp(urlBuf + len - 3, "/v4") == 0) {
        snprintf(urlBuf + len, bufSize - len, "/chat/completions"); /* 兼容智谱 GLM /v4 */
    } else {
        snprintf(urlBuf + len, bufSize - len, "/chat/completions");
    }
}

void LoadLLMConfig(LLMConfig* cfg, const char* configPath) {
    memset(cfg, 0, sizeof(LLMConfig));
    snprintf(cfg->baseUrl, sizeof(cfg->baseUrl), "https://api.deepseek.com/chat/completions");
    snprintf(cfg->model, sizeof(cfg->model), "deepseek-chat");
    cfg->useApi = true;

    const char* path = (configPath && configPath[0]) ? configPath : "llm_config.txt";
    FILE* fp = fopen(path, "rb");
    if (fp != NULL) {
        char line[1024];
        int first = 1;
        while (fgets(line, sizeof(line), fp) != NULL) {
            char* p = line;
            if (first) {
                if ((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) p += 3;
                first = 0;
            }
            TrimString(p);
            if (p[0] == '\0' || p[0] == '#') continue;
            if (strncmp(p, "API_KEY=", 8) == 0) {
                snprintf(cfg->apiKey, sizeof(cfg->apiKey), "%s", p + 8);
                TrimString(cfg->apiKey);
            } else if (strncmp(p, "BASE_URL=", 9) == 0 && p[9] != '\0') {
                snprintf(cfg->baseUrl, sizeof(cfg->baseUrl), "%s", p + 9);
                NormalizeLLMBaseUrl(cfg->baseUrl, sizeof(cfg->baseUrl));
            } else if (strncmp(p, "MODEL=", 6) == 0 && p[6] != '\0') {
                snprintf(cfg->model, sizeof(cfg->model), "%s", p + 6);
                TrimString(cfg->model);
            } else if (strncmp(p, "USE_API=", 8) == 0) {
                cfg->useApi = (strcmp(p + 8, "0") != 0 && _stricmp(p + 8, "false") != 0);
            }
        }
        fclose(fp);
    }

    const char* envKey = getenv("LLM_API_KEY");
    const char* envUrl = getenv("LLM_BASE_URL");
    const char* envModel = getenv("LLM_MODEL");
    if (envKey && envKey[0] != '\0') snprintf(cfg->apiKey, sizeof(cfg->apiKey), "%s", envKey);
    if (envUrl && envUrl[0] != '\0') {
        snprintf(cfg->baseUrl, sizeof(cfg->baseUrl), "%s", envUrl);
        NormalizeLLMBaseUrl(cfg->baseUrl, sizeof(cfg->baseUrl));
    }
    if (envModel && envModel[0] != '\0') snprintf(cfg->model, sizeof(cfg->model), "%s", envModel);

    /* 自动修正 DeepSeek 官方接口常见误填模型名 */
    if (strstr(cfg->baseUrl, "api.deepseek.com") != NULL) {
        if (strcmp(cfg->model, "deepseek-chat") != 0 && strcmp(cfg->model, "deepseek-reasoner") != 0) {
            snprintf(cfg->model, sizeof(cfg->model), "deepseek-chat");
        }
    }
}

bool SaveLLMConfig(const LLMConfig* cfg, const char* configPath) {
    const char* path = (configPath && configPath[0]) ? configPath : "llm_config.txt";
    FILE* fp = fopen(path, "wb");
    if (fp == NULL) return false;
    fprintf(fp, "# 第21关：基于大模型的股票问答系统 API 配置文件\n");
    fprintf(fp, "API_KEY=%s\n", cfg->apiKey);
    fprintf(fp, "BASE_URL=%s\n", cfg->baseUrl);
    fprintf(fp, "MODEL=%s\n", cfg->model);
    fprintf(fp, "USE_API=%d\n", cfg->useApi ? 1 : 0);
    fclose(fp);
    return true;
}

void JsonEscape(const char* src, char* dst, size_t dstSize) {
    size_t j = 0, i;
    if (dstSize == 0) return;
    for (i = 0; src[i] != '\0' && j + 6 < dstSize; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == '\"') { dst[j++] = '\\'; dst[j++] = '\"'; }
        else if (c == '\\') { dst[j++] = '\\'; dst[j++] = '\\'; }
        else if (c == '\n') { dst[j++] = '\\'; dst[j++] = 'n'; }
        else if (c == '\r') { dst[j++] = '\\'; dst[j++] = 'r'; }
        else if (c == '\t') { dst[j++] = '\\'; dst[j++] = 't'; }
        else if (c >= 0x20) { dst[j++] = (char)c; }
    }
    dst[j] = '\0';
}

bool ExtractJsonStringField(
    const char* json,
    const char* fieldName,
    char* outBuf,
    size_t outSize,
    const char* searchAfter
) {
    char pat[128];
    snprintf(pat, sizeof(pat), "\"%s\"", fieldName);
    const char* base = searchAfter ? searchAfter : json;
    const char* keyPos = strstr(base, pat);
    if (keyPos == NULL) return false;

    const char* p = strchr(keyPos + strlen(pat), ':');
    if (p == NULL) return false;
    p++;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p != '\"') return false;
    p++;

    size_t j = 0;
    while (*p != '\0' && j + 4 < outSize) {
        if (*p == '\"') {
            outBuf[j] = '\0';
            return true;
        }
        if (*p == '\\') {
            p++;
            if (*p == '\0') break;
            if (*p == 'n') outBuf[j++] = '\n';
            else if (*p == 'r') { }
            else if (*p == 't') outBuf[j++] = '\t';
            else if (*p == '\"') outBuf[j++] = '\"';
            else if (*p == '\\') outBuf[j++] = '\\';
            else if (*p == '/') outBuf[j++] = '/';
            else if (*p == 'u' && p[1] && p[2] && p[3] && p[4]) {
                char hex[5] = {p[1], p[2], p[3], p[4], '\0'};
                unsigned int cp = (unsigned int)strtoul(hex, NULL, 16);
                if (cp < 0x80) {
                    outBuf[j++] = (char)cp;
                } else if (cp < 0x800) {
                    outBuf[j++] = (char)(0xC0 | (cp >> 6));
                    outBuf[j++] = (char)(0x80 | (cp & 0x3F));
                } else {
                    outBuf[j++] = (char)(0xE0 | (cp >> 12));
                    outBuf[j++] = (char)(0x80 | ((cp >> 6) & 0x3F));
                    outBuf[j++] = (char)(0x80 | (cp & 0x3F));
                }
                p += 4;
            } else {
                outBuf[j++] = *p;
            }
            p++;
        } else {
            outBuf[j++] = *p++;
        }
    }
    outBuf[j] = '\0';
    return true;
}

static bool DoSingleWinHTTPRequest(
    const char* urlUtf8,
    const char* apiKey,
    const char* modelName,
    const char* escSys,
    const char* escUser,
    char* answerOut,
    size_t answerSize,
    DWORD* outHttpStatus,
    char* errDetailOut,
    size_t errDetailSize
) {
    char* jsonBody = (char*)calloc(1, 180000);
    if (!jsonBody) return false;

    snprintf(jsonBody, 180000,
             "{\"model\":\"%s\",\"temperature\":0.1,\"messages\":["
             "{\"role\":\"system\",\"content\":\"%s\"},"
             "{\"role\":\"user\",\"content\":\"%s\"}"
             "]}",
             modelName, escSys, escUser);

    wchar_t wUrl[1024] = {0};
    MultiByteToWideChar(CP_UTF8, 0, urlUtf8, -1, wUrl, 1023);

    wchar_t hostName[256] = {0};
    wchar_t urlPath[512] = {0};
    URL_COMPONENTS urlComp;
    memset(&urlComp, 0, sizeof(urlComp));
    urlComp.dwStructSize = sizeof(urlComp);
    urlComp.lpszHostName = hostName;
    urlComp.dwHostNameLength = 255;
    urlComp.lpszUrlPath = urlPath;
    urlComp.dwUrlPathLength = 511;

    if (!WinHttpCrackUrl(wUrl, 0, 0, &urlComp)) {
        if (errDetailOut) snprintf(errDetailOut, errDetailSize, "API URL 格式不合法: %s", urlUtf8);
        free(jsonBody);
        return false;
    }

    bool ok = false;
    HINTERNET hSession = WinHttpOpen(L"StockKG-GraphRAG/2.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                     WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (hSession != NULL) {
        WinHttpSetTimeouts(hSession, 8000, 8000, 15000, 40000);
        HINTERNET hConnect = WinHttpConnect(hSession, hostName, urlComp.nPort, 0);
        if (hConnect != NULL) {
            DWORD flags = (urlComp.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
            HINTERNET hRequest = WinHttpOpenRequest(hConnect, L"POST", urlPath, NULL,
                                                    WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
            if (hRequest != NULL) {
                char authHeaderUtf8[768];
                wchar_t headersW[896] = {0};
                snprintf(authHeaderUtf8, sizeof(authHeaderUtf8),
                         "Content-Type: application/json\r\nAuthorization: Bearer %s\r\n", apiKey);
                MultiByteToWideChar(CP_UTF8, 0, authHeaderUtf8, -1, headersW, 895);

                DWORD bodyLen = (DWORD)strlen(jsonBody);
                if (WinHttpSendRequest(hRequest, headersW, (DWORD)-1L, jsonBody, bodyLen, bodyLen, 0) &&
                    WinHttpReceiveResponse(hRequest, NULL)) {
                    DWORD statusCode = 0;
                    DWORD statusSize = sizeof(statusCode);
                    WinHttpQueryHeaders(hRequest, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                        WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize, WINHTTP_NO_HEADER_INDEX);
                    if (outHttpStatus) *outHttpStatus = statusCode;

                    char* respBuf = (char*)calloc(1, 131072);
                    size_t respLen = 0;
                    DWORD dwAvail = 0;
                    while (respBuf && WinHttpQueryDataAvailable(hRequest, &dwAvail) && dwAvail > 0) {
                        if (respLen + dwAvail >= 131070) break;
                        DWORD dwRead = 0;
                        if (WinHttpReadData(hRequest, respBuf + respLen, dwAvail, &dwRead)) {
                            respLen += dwRead;
                        } else break;
                    }
                    if (respBuf && respLen > 0) {
                        respBuf[respLen] = '\0';
                        if (statusCode == 200) {
                            const char* msgPos = strstr(respBuf, "\"message\"");
                            ok = ExtractJsonStringField(respBuf, "content", answerOut, answerSize, msgPos);
                            if (ok && answerOut[0] == '\0') ok = false;
                        } else if (errDetailOut) {
                            char apiErrMsg[256] = {0};
                            ExtractJsonStringField(respBuf, "message", apiErrMsg, sizeof(apiErrMsg), NULL);
                            snprintf(errDetailOut, errDetailSize, "HTTP %lu: %s",
                                     (unsigned long)statusCode, apiErrMsg[0] ? apiErrMsg : "接口返回非200状态");
                        }
                    }
                    free(respBuf);
                } else if (errDetailOut) {
                    snprintf(errDetailOut, errDetailSize, "网络连接超时或 TLS 握手失败 (WinHTTP Error %lu)",
                             (unsigned long)GetLastError());
                }
                WinHttpCloseHandle(hRequest);
            }
            WinHttpCloseHandle(hConnect);
        }
        WinHttpCloseHandle(hSession);
    }

    free(jsonBody);
    return ok;
}

bool CallLLMWithWinHTTP(
    const LLMConfig* cfg,
    const char* question,
    const KGSearchResult* kgRes,
    char* answerOut,
    size_t answerSize,
    char* errorMsgOut,
    size_t errorMsgSize,
    double* llmTimeMsOut
) {
    if (errorMsgOut && errorMsgSize > 0) errorMsgOut[0] = '\0';
    if (llmTimeMsOut) *llmTimeMsOut = 0.0;
    if (cfg == NULL || !cfg->useApi || cfg->apiKey[0] == '\0' || kgRes->count == 0) return false;

    double tStart = GetPerfTimeMs();

    char* contextBuf = (char*)calloc(1, 90000);
    char* userPrompt = (char*)calloc(1, 98000);
    char* escSys = (char*)calloc(1, 4096);
    char* escUser = (char*)calloc(1, 160000);
    if (!contextBuf || !userPrompt || !escSys || !escUser) {
        free(contextBuf); free(userPrompt); free(escSys); free(escUser);
        return false;
    }

    size_t pos = 0;
    int i;
    for (i = 0; i < kgRes->count && pos + 512 < 90000; i++) {
        pos += (size_t)snprintf(contextBuf + pos, 90000 - pos,
                                "[%d] %s -> %s（%s） -> %s\n",
                                i + 1,
                                kgRes->items[i].stockName,
                                kgRes->items[i].relName,
                                kgRes->items[i].attrName,
                                kgRes->items[i].targetVal);
    }

    /* System Prompt 严格对齐北京林业大学任务书第 16-17 页图 8 输出规范与防幻觉要求 */
    const char* sysPrompt =
        "你是一个严谨的金融股票知识图谱智能问答助手。\n"
        "【核心铁律】：\n"
        "1. 你必须严格且仅以用户提供的【知识图谱检索依据片段】为准生成准确、清晰、通顺的中文回答，严禁编造知识图谱中不存在的任何股票、数字或事实。\n"
        "2. 请不要使用 Markdown 粗体星号（**），直接采用清爽的纯文本分点格式（如“- 中国出版：城市为北京市[1]”），在每条事实末尾保留对应的依据编号如 [1]、[2]。\n"
        "3. 如果检索结果是股票列表且全部列出，请完整列出不要遗漏，并在末尾总结一句客观严谨的说明（例如“以上为当前知识库资料中可明确识别的相关股票”）。\n"
        "4. 当提供的检索依据完全无法回答该问题时，只输出一句话：知识图谱中无相关内容";

    snprintf(userPrompt, 98000,
             "【检索条件摘要】：%s（共命中股票 %d 支，证据三元组 %d 条）\n"
             "【知识图谱检索依据片段】：\n%s\n"
             "【用户提问】：%s\n"
             "请严格依据以上知识图谱三元组作答，并标注对应编号 [k]：",
             kgRes->querySummary, kgRes->matchedStockCount, kgRes->count, contextBuf, question);

    JsonEscape(sysPrompt, escSys, 4096);
    JsonEscape(userPrompt, escUser, 160000);

    char normUrl[512];
    snprintf(normUrl, sizeof(normUrl), "%s", cfg->baseUrl);
    NormalizeLLMBaseUrl(normUrl, sizeof(normUrl));

    DWORD httpStatus = 0;
    bool ok = DoSingleWinHTTPRequest(normUrl, cfg->apiKey, cfg->model, escSys, escUser,
                                     answerOut, answerSize, &httpStatus, errorMsgOut, errorMsgSize);

    /* 若在 DeepSeek 接口因模型名拼写问题返回 400，自动兜底用 deepseek-chat 重试一次 */
    if (!ok && httpStatus == 400 && strstr(normUrl, "api.deepseek.com") != NULL &&
        strcmp(cfg->model, "deepseek-chat") != 0) {
        ok = DoSingleWinHTTPRequest(normUrl, cfg->apiKey, "deepseek-chat", escSys, escUser,
                                    answerOut, answerSize, &httpStatus, errorMsgOut, errorMsgSize);
        if (ok && errorMsgOut) errorMsgOut[0] = '\0';
    }

    if (llmTimeMsOut) *llmTimeMsOut = GetPerfTimeMs() - tStart;

    free(contextBuf);
    free(userPrompt);
    free(escSys);
    free(escUser);
    return ok;
}

void GenerateLocalKGAnswer(const KGSearchResult* kgRes, char* answerOut, size_t answerSize) {
    if (kgRes == NULL || kgRes->count == 0 || kgRes->kind == QA_QUERY_NONE) {
        snprintf(answerOut, answerSize, "知识图谱中无相关内容");
        return;
    }

    size_t pos = 0;
    int i;

    if (kgRes->kind == QA_QUERY_PEER_2HOP) {
        pos += (size_t)snprintf(answerOut + pos, answerSize - pos,
                                "通过知识图谱二跳关联路径检索，%s的其他股票共有 %d 支（基准依据：%s -> %s -> %s[1]）：\n\n",
                                kgRes->querySummary,
                                kgRes->matchedStockCount,
                                kgRes->items[0].stockName,
                                kgRes->items[0].relName,
                                kgRes->items[0].targetVal);
        for (i = 1; i < kgRes->count && pos + 512 < answerSize; i++) {
            pos += (size_t)snprintf(answerOut + pos, answerSize - pos,
                                    "- %s：%s为%s[%d]\n",
                                    kgRes->items[i].stockName,
                                    kgRes->items[i].attrName,
                                    kgRes->items[i].targetVal,
                                    i + 1);
        }
        snprintf(answerOut + pos, answerSize - pos,
                 "\n以上为当前知识图谱中与%s共享同一属性顶点的全部关联股票。",
                 kgRes->items[0].stockName);
    } else if (kgRes->kind == QA_QUERY_SINGLE_STOCK) {
        pos += (size_t)snprintf(answerOut + pos, answerSize - pos,
                                "根据股票知识图谱检索结果，%s的相关信息如下：\n\n",
                                kgRes->querySummary);
        for (i = 0; i < kgRes->count && pos + 512 < answerSize; i++) {
            pos += (size_t)snprintf(answerOut + pos, answerSize - pos,
                                    "- %s（%s）：%s[%d]\n",
                                    kgRes->items[i].stockName,
                                    kgRes->items[i].attrName,
                                    kgRes->items[i].targetVal,
                                    i + 1);
        }
        snprintf(answerOut + pos, answerSize - pos,
                 "\n以上为当前知识库资料中可明确识别的实证信息，严格以知识图谱三元组为依据。");
    } else {
        if (kgRes->isCountQuestion) {
            pos += (size_t)snprintf(answerOut + pos, answerSize - pos,
                                    "根据当前知识图谱统计，%s的股票共有 %d 支，具体名单如下：\n\n",
                                    kgRes->querySummary, kgRes->matchedStockCount);
        } else {
            pos += (size_t)snprintf(answerOut + pos, answerSize - pos,
                                    "根据资料中%s的股票有：\n\n",
                                    kgRes->querySummary);
        }

        int lastStockVex = -1;
        for (i = 0; i < kgRes->count && pos + 512 < answerSize; i++) {
            const EvidenceTriple* it = &kgRes->items[i];
            if (it->stockVex != lastStockVex) {
                if (lastStockVex != -1) {
                    pos += (size_t)snprintf(answerOut + pos, answerSize - pos, "\n");
                }
                pos += (size_t)snprintf(answerOut + pos, answerSize - pos,
                                        "- %s：%s为%s[%d]",
                                        it->stockName, it->attrName, it->targetVal, i + 1);
                lastStockVex = it->stockVex;
            } else {
                pos += (size_t)snprintf(answerOut + pos, answerSize - pos,
                                        "；%s为%s[%d]",
                                        it->attrName, it->targetVal, i + 1);
            }
        }
        snprintf(answerOut + pos, answerSize - pos,
                 "\n\n以上为当前知识库资料中可明确识别的相关股票（共 %d 支）；部分公司条目若缺少对应字段，无法据此判断。",
                 kgRes->matchedStockCount);
    }
}

void AnswerStockQuestion(
    const ALGraph* G,
    const LLMConfig* cfg,
    const char* question,
    int* sessionFocusStockVex,
    KGSearchResult* outKgRes,
    char* answerOut,
    size_t answerSize,
    char* modeOut,
    size_t modeSize,
    char* apiWarnOut,
    size_t apiWarnSize,
    double* llmTimeMsOut
) {
    int prevFocus = (sessionFocusStockVex != NULL) ? *sessionFocusStockVex : -1;
    SearchKnowledgeGraphForQA(G, question, prevFocus, outKgRes);

    if (outKgRes->anchorStockVex != -1 && sessionFocusStockVex != NULL) {
        *sessionFocusStockVex = outKgRes->anchorStockVex;
    }

    if (apiWarnOut && apiWarnSize > 0) apiWarnOut[0] = '\0';
    if (llmTimeMsOut) *llmTimeMsOut = 0.0;

    /* 第一道防幻觉硬防线：图谱未命中任何相关三元组时，不调用大模型，直接统一输出标准答案 */
    if (outKgRes->count == 0 || outKgRes->kind == QA_QUERY_NONE) {
        snprintf(answerOut, answerSize, "知识图谱中无相关内容");
        if (modeOut) snprintf(modeOut, modeSize, "no_match");
        return;
    }

    /* 第二道生成层：若启用了大模型 API Key，优先调用大模型基于真实三元组生成自然语言回答 */
    if (cfg != NULL && cfg->useApi && cfg->apiKey[0] != '\0') {
        char errBuf[256] = {0};
        if (CallLLMWithWinHTTP(cfg, question, outKgRes, answerOut, answerSize, errBuf, sizeof(errBuf), llmTimeMsOut)) {
            if (modeOut) snprintf(modeOut, modeSize, "api");
            return;
        }
        if (apiWarnOut && errBuf[0] != '\0') {
            snprintf(apiWarnOut, apiWarnSize, "%s（已自动无缝切换至本地知识图谱生成引擎）", errBuf);
        }
    }

    /* 离线/无密钥/断网兜底：本地确定性模板生成，保证任何环境下 100% 可用且零幻觉 */
    GenerateLocalKGAnswer(outKgRes, answerOut, answerSize);
    if (modeOut) snprintf(modeOut, modeSize, "local_kg");
}
