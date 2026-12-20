#ifndef STOCK_ALGOS_H
#define STOCK_ALGOS_H

#include "stock_data.h"
#include "kg_qa_core.h"

/*================ 一、第 4~10 关：7 种查找策略与 ASL 对比 ================*/

typedef struct {
    bool found;
    double asl;                  /* 成功查找平均查找长度 ASL */
    int comparisons;             /* 本次查找实际比较次数 */
    int extraPos;                /* 散列表地址 / 顺序表位序 / 命中条数 */
    double elapsedUs;            /* 本次查找耗时（微秒） */
    int matchedIndices[64];      /* 命中的股票在 SqList 中的 1-based 下标（字典树前缀可命中多支） */
    int matchedCount;
    char algoName[128];
    char note[256];
} SearchAlgoResult;

typedef struct {
    double seqAsl;
    double binaryAsl;
    double bstAsl;
    double btreeAsl;
    double trieAsl;
    double hashOpenAsl;
    double hashChainAsl;
} AllAslSummary;

void RunStockSearchAlgo(const SqList* L, const char* algo, const char* query, SearchAlgoResult* out);
void ComputeAll7AslSummary(const SqList* L, AllAslSummary* out);

/*================ 二、第 11~14 关：4 种排序算法与 KCN/RMN 统计 ================*/

typedef struct {
    int stockPos;                /* 原 SqList 中的 1-based 位置（第 14 关汇总模式为 0） */
    char stockcode[32];
    char indusname[64];
    char briname[32];
    char city[64];
    char date[32];
    double volume;
    double closeprice;
    double turnover;
} SortRowItem;

typedef struct {
    SortRowItem items[600];
    int count;
    long long kcn;               /* 关键字比较次数 */
    long long rmn;               /* 记录移动次数 */
    double elapsedUs;
    char algoName[128];
    char desc[256];
} SortAlgoResult;

void RunStockSortAlgo(
    const SqList* L,
    const char* algo,
    const char* dateStr,
    const char* cityOrBriname,
    SortAlgoResult* out
);

/*================ 三、第 17~18 关：BF 规则实体识别 & 关系抽取 ================*/

int RunBFEntityRecognition(const char* text, const char* rule, char results[][256], int maxResults);

typedef struct {
    char entity1[128];
    char relation[64];
    char entity2[256];
} ExtractedTriple;

int RunBFRelationExtraction(
    const char* text,
    const char* entity1,
    const char* entity2,
    ExtractedTriple* outTriples,
    int maxTriples
);

/*================ 四、第 20 关：基于知识图谱的股票推荐 ================*/

size_t RunKGStockRecommendJson(
    const ALGraph* G,
    const char* entityName,
    char* outJson,
    size_t outSize
);

#endif /* STOCK_ALGOS_H */
