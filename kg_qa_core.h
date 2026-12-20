#ifndef KG_QA_CORE_H
#define KG_QA_CORE_H

#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <stddef.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MVNum 30000
#define MAX_EVIDENCE 1024

/* 关系类型与实体类型全局常量表（与第 19/20 关严格一致） */
extern const char* Relationship[9];
extern const char* AttrDisplayName[9];
extern const char* Entity[10];

/* 邻接表边结点 */
typedef struct ArcNode {
    int adjvex;              /* 目标顶点下标 */
    int relationship;        /* 关系类型下标 (0 ~ 8) */
    struct ArcNode* nextarc; /* 下一条边指针 */
} ArcNode;

/* 邻接表顶点结点 */
typedef struct VNode {
    int entity;              /* 实体类型下标 (0 ~ 9) */
    char* info;              /* 实体文本内容 */
    ArcNode* firstarc;       /* 边链表头指针 */
} VNode, AdjList[MVNum];

/* 无向知识图谱邻接表 */
typedef struct {
    AdjList vertices;
    int vexnum;
    int arcnum;
} ALGraph;

/* 单条检索依据三元组 */
typedef struct {
    int stockVex;            /* 关联股票顶点下标 */
    char stockName[128];     /* 股票简称 */
    int targetVex;           /* 属性实体顶点下标（用于前端子图可视化） */
    int targetEntityType;    /* 属性实体类型下标 (0 ~ 9) */
    int relIdx;              /* 关系下标 (0 ~ 8) */
    char attrName[64];       /* 属性可读名（如“城市”、“主营业务”） */
    char relName[64];        /* 原始关系名（如“位于城市”、“主营业务为”） */
    char targetVal[2048];    /* 属性值文本 */
} EvidenceTriple;

/* 检索查询意图类别 */
typedef enum {
    QA_QUERY_NONE = 0,       /* 未命中任何知识图谱内容（越界/无关问题） */
    QA_QUERY_SINGLE_STOCK,   /* 单支或多支指定股票属性查询/对比 */
    QA_QUERY_FILTER_LIST,    /* 按地区/行业/交易所/业务关键词多条件筛选股票 */
    QA_QUERY_PEER_2HOP       /* 二跳（2-hop）同行业/同地区关联股票挖掘推荐 */
} QAQueryKind;

/* 知识图谱检索结果集 */
typedef struct {
    EvidenceTriple items[MAX_EVIDENCE];
    int count;                   /* 检索依据三元组总条数 */
    int matchedStockCount;       /* 命中的不重复股票支数 */
    int anchorStockVex;          /* 主焦点股票顶点下标（用于多轮对话指代消解，无则为 -1） */
    QAQueryKind kind;            /* 查询意图类型 */
    bool isCountQuestion;        /* 用户是否在询问“有多少支/几家”数量统计 */
    char querySummary[512];      /* 检索条件人类可读摘要 */
    double searchTimeMs;         /* 图谱检索耗时（毫秒） */
} KGSearchResult;

/* 大模型接口配置 */
typedef struct {
    char apiKey[512];
    char baseUrl[512];
    char model[128];
    bool useApi;                 /* 是否启用在线大模型 API（false 则强制走离线图谱引擎） */
} LLMConfig;

/* 一、邻接表知识图谱构建与销毁 */
int LocateEntity(const char* str);
int LocateRelationship(const char* str);
void InitALGraph(ALGraph* G);
void FreeALGraph(ALGraph* G);
void CreateAdjList(ALGraph* G, const char* filename);
int LocateVex(const ALGraph* G, const char* str);
void CreateUDG(ALGraph* G, const char* filename);

/* 二、自然语言语义分析与知识图谱子图检索（支持上下文指代消解与二跳推理） */
void TrimString(char* s);
void SearchKnowledgeGraphForQA(
    const ALGraph* G,
    const char* rawQuestion,
    int lastFocusStockVex,
    KGSearchResult* res
);

/* 三、大模型配置管理、WinHTTP 原生调用与本地零幻觉生成引擎 */
void NormalizeLLMBaseUrl(char* urlBuf, size_t bufSize);
void LoadLLMConfig(LLMConfig* cfg, const char* configPath);
bool SaveLLMConfig(const LLMConfig* cfg, const char* configPath);
void JsonEscape(const char* src, char* dst, size_t dstSize);
bool ExtractJsonStringField(
    const char* json,
    const char* fieldName,
    char* outBuf,
    size_t outSize,
    const char* searchAfter
);

bool CallLLMWithWinHTTP(
    const LLMConfig* cfg,
    const char* question,
    const KGSearchResult* kgRes,
    char* answerOut,
    size_t answerSize,
    char* errorMsgOut,
    size_t errorMsgSize,
    double* llmTimeMsOut
);

void GenerateLocalKGAnswer(
    const KGSearchResult* kgRes,
    char* answerOut,
    size_t answerSize
);

/* 统一问答入口：整合检索 -> 边界拦截 -> 在线API/本地兜底 */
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
);

#ifdef __cplusplus
}
#endif

#endif /* KG_QA_CORE_H */
