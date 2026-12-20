#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include "stock_algos.h"

static double GetPerfUs(void) {
    LARGE_INTEGER f, c;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1000000.0 / (double)f.QuadPart;
}

/*======================================================================
 * 一、第 4~10 关：7 种查找数据结构与真实 ASL 计算
 *======================================================================*/

/* --- 第 4 关：顺序查找 --- */
static void SearchSequential(const SqList* L, const char* key, SearchAlgoResult* out) {
    snprintf(out->algoName, sizeof(out->algoName), "第 4 关 · 顺序查找 (Sequential Search)");
    double t0 = GetPerfUs();
    int i, cmp = 0;
    for (i = 1; i <= L->length; i++) {
        cmp++;
        if (strcmp(L->elem[i].sname, key) == 0) {
            out->found = true;
            out->matchedIndices[0] = i;
            out->matchedCount = 1;
            out->extraPos = i;
            break;
        }
    }
    out->elapsedUs = GetPerfUs() - t0;
    out->comparisons = cmp;
    out->asl = L->length > 0 ? (L->length + 1.0) / 2.0 : 0.0;
    snprintf(out->note, sizeof(out->note), "从表头顺序比较英文名，ASL = (n + 1) / 2 = %.2f", out->asl);
}

/* --- 第 5 关：冒泡排序 + 折半查找 --- */
static double CalcBinaryTreeASL(int n) {
    if (n <= 0) return 0.0;
    long long totalDepth = 0;
    int i;
    for (i = 1; i <= n; i++) {
        int low = 1, high = n, d = 0;
        while (low <= high) {
            int mid = (low + high) / 2;
            d++;
            if (mid == i) break;
            else if (i < mid) high = mid - 1;
            else low = mid + 1;
        }
        totalDepth += d;
    }
    return (double)totalDepth / (double)n;
}

static void SearchBinary(const SqList* L, const char* key, SearchAlgoResult* out) {
    snprintf(out->algoName, sizeof(out->algoName), "第 5 关 · 折半查找 (Binary Search)");
    int n = L->length;
    int* order = (int*)malloc((size_t)(n + 1) * sizeof(int));
    int i, j;
    for (i = 1; i <= n; i++) order[i] = i;

    /* 冒泡排序按英文名 ASCII 字典序升序排列索引 */
    for (i = 1; i < n; i++) {
        bool swapped = false;
        for (j = 1; j <= n - i; j++) {
            if (strcmp(L->elem[order[j]].sname, L->elem[order[j + 1]].sname) > 0) {
                int tmp = order[j]; order[j] = order[j + 1]; order[j + 1] = tmp;
                swapped = true;
            }
        }
        if (!swapped) break;
    }

    double t0 = GetPerfUs();
    int low = 1, high = n, cmp = 0;
    while (low <= high) {
        int mid = (low + high) / 2;
        cmp++;
        int r = strcmp(key, L->elem[order[mid]].sname);
        if (r == 0) {
            out->found = true;
            out->matchedIndices[0] = order[mid];
            out->matchedCount = 1;
            out->extraPos = mid;
            break;
        } else if (r < 0) {
            high = mid - 1;
        } else {
            low = mid + 1;
        }
    }
    out->elapsedUs = GetPerfUs() - t0;
    out->comparisons = cmp;
    out->asl = CalcBinaryTreeASL(n);
    snprintf(out->note, sizeof(out->note), "冒泡排序后构建有序表折半判定树，本次比较 %d 次，理论 ASL = %.2f", cmp, out->asl);
    free(order);
}

/* --- 第 6 关：二叉排序树 (BST) --- */
typedef struct BSTNode {
    int stockPos;
    struct BSTNode* lchild;
    struct BSTNode* rchild;
} BSTNode;

static void InsertBST(BSTNode** T, const SqList* L, int pos) {
    if (*T == NULL) {
        *T = (BSTNode*)calloc(1, sizeof(BSTNode));
        (*T)->stockPos = pos;
        return;
    }
    int r = strcmp(L->elem[pos].sname, L->elem[(*T)->stockPos].sname);
    if (r < 0) InsertBST(&(*T)->lchild, L, pos);
    else if (r > 0) InsertBST(&(*T)->rchild, L, pos);
}

static long long SumBSTDepth(const BSTNode* T, int depth) {
    if (T == NULL) return 0;
    return depth + SumBSTDepth(T->lchild, depth + 1) + SumBSTDepth(T->rchild, depth + 1);
}

static void FreeBST(BSTNode* T) {
    if (!T) return;
    FreeBST(T->lchild);
    FreeBST(T->rchild);
    free(T);
}

static double BuildAndMeasureBST(const SqList* L, const char* key, SearchAlgoResult* out) {
    BSTNode* root = NULL;
    int i;
    for (i = 1; i <= L->length; i++) InsertBST(&root, L, i);
    double asl = L->length > 0 ? (double)SumBSTDepth(root, 1) / (double)L->length : 0.0;

    if (out != NULL && key != NULL) {
        snprintf(out->algoName, sizeof(out->algoName), "第 6 关 · 二叉排序树查找 (BST)");
        double t0 = GetPerfUs();
        BSTNode* p = root;
        int cmp = 0;
        while (p != NULL) {
            cmp++;
            int r = strcmp(key, L->elem[p->stockPos].sname);
            if (r == 0) {
                out->found = true;
                out->matchedIndices[0] = p->stockPos;
                out->matchedCount = 1;
                out->extraPos = p->stockPos;
                break;
            } else if (r < 0) p = p->lchild;
            else p = p->rchild;
        }
        out->elapsedUs = GetPerfUs() - t0;
        out->comparisons = cmp;
        out->asl = asl;
        snprintf(out->note, sizeof(out->note), "按英文名动态建树，本次路径深度 %d，整树 ASL = %.2f", cmp, asl);
    }
    FreeBST(root);
    return asl;
}

/* --- 第 7 关：3 阶 B 树 --- */
#define BT_M 3
typedef struct BTNode {
    int keynum;
    struct BTNode* parent;
    char K[BT_M + 1][128];
    struct BTNode* ptr[BT_M + 1];
    int recPos[BT_M + 1];
} BTNode;

typedef struct {
    BTNode* pt;
    int i;
    int tag;
    int cmp;
} BTResult;

static int BTFindInNode(const BTNode* p, const char* k, int* cmp) {
    int i = 0;
    while (i < p->keynum) {
        if (cmp) (*cmp)++;
        if (strcmp(p->K[i + 1], k) <= 0) i++;
        else break;
    }
    return i;
}

static BTResult BTSearch(BTNode* T, const char* k) {
    BTNode* p = T;
    BTNode* q = NULL;
    int i = 0, cmp = 0;
    bool found = false;
    while (p != NULL && !found) {
        i = BTFindInNode(p, k, &cmp);
        if (i > 0 && strcmp(p->K[i], k) == 0) {
            found = true;
        } else {
            q = p;
            p = p->ptr[i];
        }
    }
    BTResult res;
    res.cmp = cmp;
    if (found) { res.pt = p; res.i = i; res.tag = 1; }
    else { res.pt = q; res.i = i; res.tag = 0; }
    return res;
}

static void BTInsertIntoNode(BTNode* q, int i, const char* k, int recPos, BTNode* ap) {
    int j;
    for (j = q->keynum; j >= i + 1; j--) {
        strcpy(q->K[j + 1], q->K[j]);
        q->recPos[j + 1] = q->recPos[j];
        q->ptr[j + 1] = q->ptr[j];
    }
    snprintf(q->K[i + 1], sizeof(q->K[i + 1]), "%s", k);
    q->recPos[i + 1] = recPos;
    q->ptr[i + 1] = ap;
    if (ap) ap->parent = q;
    q->keynum++;
}

static void BTSplit(BTNode* q, int s, BTNode** ap) {
    *ap = (BTNode*)calloc(1, sizeof(BTNode));
    (*ap)->ptr[0] = q->ptr[s];
    if ((*ap)->ptr[0]) (*ap)->ptr[0]->parent = *ap;
    int j;
    for (j = s + 1; j <= BT_M; j++) {
        strcpy((*ap)->K[j - s], q->K[j]);
        (*ap)->recPos[j - s] = q->recPos[j];
        (*ap)->ptr[j - s] = q->ptr[j];
        if ((*ap)->ptr[j - s]) (*ap)->ptr[j - s]->parent = *ap;
    }
    (*ap)->keynum = BT_M - s;
    (*ap)->parent = q->parent;
    q->keynum = s - 1;
}

static void BTInsert(BTNode** T, const char* k, int recPos) {
    if (*T == NULL) {
        *T = (BTNode*)calloc(1, sizeof(BTNode));
        (*T)->keynum = 1;
        snprintf((*T)->K[1], sizeof((*T)->K[1]), "%s", k);
        (*T)->recPos[1] = recPos;
        return;
    }
    BTResult r = BTSearch(*T, k);
    if (r.tag == 1) return;

    BTNode* q = r.pt;
    int i = r.i;
    char xk[128];
    snprintf(xk, sizeof(xk), "%s", k);
    int xPos = recPos;
    BTNode* ap = NULL;
    bool finished = false;

    while (q != NULL && !finished) {
        BTInsertIntoNode(q, i, xk, xPos, ap);
        if (q->keynum < BT_M) {
            finished = true;
        } else {
            int s = (BT_M + 1) / 2; /* s = 2 */
            char upKey[128];
            strcpy(upKey, q->K[s]);
            int upPos = q->recPos[s];
            BTSplit(q, s, &ap);
            strcpy(xk, upKey);
            xPos = upPos;
            q = q->parent;
            if (q != NULL) i = BTFindInNode(q, xk, NULL);
        }
    }
    if (!finished) {
        BTNode* newRoot = (BTNode*)calloc(1, sizeof(BTNode));
        newRoot->keynum = 1;
        strcpy(newRoot->K[1], xk);
        newRoot->recPos[1] = xPos;
        newRoot->ptr[0] = *T;
        newRoot->ptr[1] = ap;
        if (*T) (*T)->parent = newRoot;
        if (ap) ap->parent = newRoot;
        *T = newRoot;
    }
}

static void SumBTDepth(const BTNode* T, int depth, long long* sumDepth, int* totalKeys) {
    if (!T) return;
    int i;
    for (i = 1; i <= T->keynum; i++) {
        *sumDepth += depth;
        (*totalKeys)++;
    }
    for (i = 0; i <= T->keynum; i++) {
        SumBTDepth(T->ptr[i], depth + 1, sumDepth, totalKeys);
    }
}

static void FreeBTree(BTNode* T) {
    if (!T) return;
    int i;
    for (i = 0; i <= T->keynum; i++) FreeBTree(T->ptr[i]);
    free(T);
}

static double BuildAndMeasureBTree(const SqList* L, const char* key, SearchAlgoResult* out) {
    BTNode* root = NULL;
    int i;
    for (i = 1; i <= L->length; i++) BTInsert(&root, L->elem[i].sname, i);

    long long sumD = 0;
    int totalK = 0;
    SumBTDepth(root, 1, &sumD, &totalK);
    double asl = totalK > 0 ? (double)sumD / (double)totalK : 0.0;

    if (out != NULL && key != NULL) {
        snprintf(out->algoName, sizeof(out->algoName), "第 7 关 · 3 阶 B 树查找 (B-Tree, m=3)");
        double t0 = GetPerfUs();
        BTResult r = BTSearch(root, key);
        out->elapsedUs = GetPerfUs() - t0;
        out->comparisons = r.cmp;
        out->asl = asl;
        if (r.tag == 1) {
            out->found = true;
            out->matchedIndices[0] = r.pt->recPos[r.i];
            out->matchedCount = 1;
            out->extraPos = r.pt->recPos[r.i];
        }
        snprintf(out->note, sizeof(out->note), "所有叶结点严格同层，树高大幅降低，B 树 ASL = %.2f", asl);
    }
    FreeBTree(root);
    return asl;
}

/* --- 第 8 关：128 叉字典树前缀查找 (Trie) --- */
typedef struct TrieNode {
    int stockPos; /* > 0 表示某股票英文名终点 */
    struct TrieNode* child[128];
} TrieNode;

static void InsertTrie(TrieNode* root, const char* s, int pos) {
    TrieNode* p = root;
    int i;
    for (i = 0; s[i] != '\0'; i++) {
        unsigned char ch = (unsigned char)s[i];
        if (ch >= 128) continue;
        if (p->child[ch] == NULL) p->child[ch] = (TrieNode*)calloc(1, sizeof(TrieNode));
        p = p->child[ch];
    }
    p->stockPos = pos;
}

static void CollectTrieMatches(const TrieNode* node, int* outIdx, int* outCnt, int maxOut) {
    if (!node || *outCnt >= maxOut) return;
    if (node->stockPos > 0) {
        outIdx[(*outCnt)++] = node->stockPos;
    }
    int c;
    for (c = 0; c < 128 && *outCnt < maxOut; c++) {
        if (node->child[c]) CollectTrieMatches(node->child[c], outIdx, outCnt, maxOut);
    }
}

static void FreeTrie(TrieNode* node) {
    if (!node) return;
    int c;
    for (c = 0; c < 128; c++) {
        if (node->child[c]) FreeTrie(node->child[c]);
    }
    free(node);
}

static double BuildAndMeasureTrie(const SqList* L, const char* prefix, SearchAlgoResult* out) {
    TrieNode* root = (TrieNode*)calloc(1, sizeof(TrieNode));
    long long sumLen = 0;
    int i;
    for (i = 1; i <= L->length; i++) {
        InsertTrie(root, L->elem[i].sname, i);
        sumLen += (long long)strlen(L->elem[i].sname);
    }
    double asl = L->length > 0 ? (double)sumLen / (double)L->length : 0.0;

    if (out != NULL && prefix != NULL) {
        snprintf(out->algoName, sizeof(out->algoName), "第 8 关 · 字典树前缀查找 (Trie, 128-way)");
        double t0 = GetPerfUs();
        TrieNode* p = root;
        int cmp = 0;
        bool ok = (prefix[0] != '\0');
        for (i = 0; prefix[i] != '\0'; i++) {
            unsigned char ch = (unsigned char)prefix[i];
            cmp++;
            if (ch >= 128 || p->child[ch] == NULL) {
                ok = false;
                break;
            }
            p = p->child[ch];
        }
        if (ok) {
            CollectTrieMatches(p, out->matchedIndices, &out->matchedCount, 64);
            out->found = (out->matchedCount > 0);
            out->extraPos = out->matchedCount;
        }
        out->elapsedUs = GetPerfUs() - t0;
        out->comparisons = cmp;
        out->asl = asl;
        snprintf(out->note, sizeof(out->note), "支持英文名前缀匹配（如输入 Espressif），共命中 %d 支股票，字典树 ASL = %.2f", out->matchedCount, asl);
    }
    FreeTrie(root);
    return asl;
}

/* --- 散列函数（任务书表 3：sum(int(c_i) * i^2) % 397，表长 m=400） --- */
static int StockHashFunc(const char* key) {
    unsigned long long sum = 0;
    int i;
    for (i = 0; key[i] != '\0'; i++) {
        sum += (unsigned long long)(unsigned char)key[i] * (unsigned long long)i * (unsigned long long)i;
    }
    return (int)(sum % 397ULL);
}

/* --- 第 9 关：开放地址法线性探测散列 --- */
static double BuildAndMeasureHashOpen(const SqList* L, const char* key, SearchAlgoResult* out) {
    int table[400];
    memset(table, 0, sizeof(table));
    long long totalProbes = 0;
    int i;
    for (i = 1; i <= L->length; i++) {
        int h = StockHashFunc(L->elem[i].sname);
        int probes = 1;
        while (table[h] != 0) {
            h = (h + 1) % 400;
            probes++;
        }
        table[h] = i;
        totalProbes += probes;
    }
    double asl = L->length > 0 ? (double)totalProbes / (double)L->length : 0.0;

    if (out != NULL && key != NULL) {
        snprintf(out->algoName, sizeof(out->algoName), "第 9 关 · 开放地址法散列查找 (m=400, p=397)");
        double t0 = GetPerfUs();
        int h = StockHashFunc(key);
        int cmp = 0;
        int steps = 0;
        while (steps < 400 && table[h] != 0) {
            cmp++;
            if (strcmp(L->elem[table[h]].sname, key) == 0) {
                out->found = true;
                out->matchedIndices[0] = table[h];
                out->matchedCount = 1;
                out->extraPos = h;
                break;
            }
            h = (h + 1) % 400;
            steps++;
        }
        out->elapsedUs = GetPerfUs() - t0;
        out->comparisons = cmp;
        out->asl = asl;
        snprintf(out->note, sizeof(out->note), "线性探测散列位置=%d，本次探测 %d 次，全表成功 ASL = %.2f",
                 out->found ? out->extraPos : -1, cmp, asl);
    }
    return asl;
}

/* --- 第 10 关：链地址法散列 --- */
typedef struct ChainNode {
    int stockPos;
    struct ChainNode* next;
} ChainNode;

static double BuildAndMeasureHashChain(const SqList* L, const char* key, SearchAlgoResult* out) {
    ChainNode* heads[400];
    memset(heads, 0, sizeof(heads));
    int bucketLen[400];
    memset(bucketLen, 0, sizeof(bucketLen));

    long long totalSteps = 0;
    int i;
    for (i = 1; i <= L->length; i++) {
        int h = StockHashFunc(L->elem[i].sname);
        ChainNode* node = (ChainNode*)calloc(1, sizeof(ChainNode));
        node->stockPos = i;
        /* 尾插法保持插入顺序 */
        if (heads[h] == NULL) {
            heads[h] = node;
        } else {
            ChainNode* tail = heads[h];
            while (tail->next != NULL) tail = tail->next;
            tail->next = node;
        }
        bucketLen[h]++;
        totalSteps += bucketLen[h];
    }
    double asl = L->length > 0 ? (double)totalSteps / (double)L->length : 0.0;

    if (out != NULL && key != NULL) {
        snprintf(out->algoName, sizeof(out->algoName), "第 10 关 · 链地址法散列查找 (m=400, p=397)");
        double t0 = GetPerfUs();
        int h = StockHashFunc(key);
        int cmp = 0;
        ChainNode* p = heads[h];
        while (p != NULL) {
            cmp++;
            if (strcmp(L->elem[p->stockPos].sname, key) == 0) {
                out->found = true;
                out->matchedIndices[0] = p->stockPos;
                out->matchedCount = 1;
                out->extraPos = h;
                break;
            }
            p = p->next;
        }
        out->elapsedUs = GetPerfUs() - t0;
        out->comparisons = cmp;
        out->asl = asl;
        snprintf(out->note, sizeof(out->note), "桶槽位=%d，本次链表比较 %d 次，全表成功 ASL = %.2f",
                 out->found ? out->extraPos : -1, cmp, asl);
    }

    for (i = 0; i < 400; i++) {
        ChainNode* p = heads[i];
        while (p) { ChainNode* nx = p->next; free(p); p = nx; }
    }
    return asl;
}

void RunStockSearchAlgo(const SqList* L, const char* algo, const char* query, SearchAlgoResult* out) {
    memset(out, 0, sizeof(*out));
    out->extraPos = -1;
    if (strcmp(algo, "seq") == 0) SearchSequential(L, query, out);
    else if (strcmp(algo, "binary") == 0) SearchBinary(L, query, out);
    else if (strcmp(algo, "bst") == 0) BuildAndMeasureBST(L, query, out);
    else if (strcmp(algo, "btree") == 0) BuildAndMeasureBTree(L, query, out);
    else if (strcmp(algo, "trie") == 0) BuildAndMeasureTrie(L, query, out);
    else if (strcmp(algo, "hash_open") == 0) BuildAndMeasureHashOpen(L, query, out);
    else if (strcmp(algo, "hash_chain") == 0) BuildAndMeasureHashChain(L, query, out);
    else SearchSequential(L, query, out);
}

void ComputeAll7AslSummary(const SqList* L, AllAslSummary* out) {
    out->seqAsl = L->length > 0 ? (L->length + 1.0) / 2.0 : 0.0;
    out->binaryAsl = CalcBinaryTreeASL(L->length);
    out->bstAsl = BuildAndMeasureBST(L, NULL, NULL);
    out->btreeAsl = BuildAndMeasureBTree(L, NULL, NULL);
    out->trieAsl = BuildAndMeasureTrie(L, NULL, NULL);
    out->hashOpenAsl = BuildAndMeasureHashOpen(L, NULL, NULL);
    out->hashChainAsl = BuildAndMeasureHashChain(L, NULL, NULL);
}

/*======================================================================
 * 二、第 11~14 关：4 种排序算法与 KCN / RMN 统计
 *======================================================================*/

static int FindDateDetailIdx(const stock* s, const char* dateStr) {
    int i;
    for (i = 0; i < s->detail_count; i++) {
        if (strcmp(s->detail[i].date, dateStr) == 0) return i;
    }
    return -1;
}

/* 快速排序划分 */
static int QuickPartition(SortRowItem* arr, int low, int high, long long* kcn, long long* rmn) {
    SortRowItem pivot = arr[low];
    (*rmn)++;
    while (low < high) {
        while (low < high) {
            (*kcn)++;
            if (arr[high].volume >= pivot.volume) high--;
            else break;
        }
        if (low < high) { arr[low] = arr[high]; (*rmn)++; }
        while (low < high) {
            (*kcn)++;
            if (arr[low].volume <= pivot.volume) low++;
            else break;
        }
        if (low < high) { arr[high] = arr[low]; (*rmn)++; }
    }
    arr[low] = pivot;
    (*rmn)++;
    return low;
}

static void QuickSortRec(SortRowItem* arr, int low, int high, long long* kcn, long long* rmn) {
    if (low < high) {
        int piv = QuickPartition(arr, low, high, kcn, rmn);
        QuickSortRec(arr, low, piv - 1, kcn, rmn);
        QuickSortRec(arr, piv + 1, high, kcn, rmn);
    }
}

/* 大根堆调整（1-based 数组 arr[1..len]） */
static void HeapAdjust(SortRowItem* arr, int s, int m, long long* kcn, long long* rmn) {
    SortRowItem rc = arr[s];
    (*rmn)++;
    int j;
    for (j = 2 * s; j <= m; j *= 2) {
        if (j < m) {
            (*kcn)++;
            if (arr[j].volume < arr[j + 1].volume) j++;
        }
        (*kcn)++;
        if (rc.volume >= arr[j].volume) break;
        arr[s] = arr[j];
        (*rmn)++;
        s = j;
    }
    arr[s] = rc;
    (*rmn)++;
}

/* 归并排序 */
static void MergeTwo(SortRowItem* arr, SortRowItem* tmp, int low, int mid, int high, long long* kcn, long long* rmn) {
    int i = low, j = mid + 1, k = low;
    while (i <= mid && j <= high) {
        (*kcn)++;
        if (arr[i].volume <= arr[j].volume) { tmp[k++] = arr[i++]; (*rmn)++; }
        else { tmp[k++] = arr[j++]; (*rmn)++; }
    }
    while (i <= mid) { tmp[k++] = arr[i++]; (*rmn)++; }
    while (j <= high) { tmp[k++] = arr[j++]; (*rmn)++; }
    for (i = low; i <= high; i++) { arr[i] = tmp[i]; (*rmn)++; }
}

static void MergeSortRec(SortRowItem* arr, SortRowItem* tmp, int low, int high, long long* kcn, long long* rmn) {
    if (low < high) {
        int mid = (low + high) / 2;
        MergeSortRec(arr, tmp, low, mid, kcn, rmn);
        MergeSortRec(arr, tmp, mid + 1, high, kcn, rmn);
        MergeTwo(arr, tmp, low, mid, high, kcn, rmn);
    }
}

void RunStockSortAlgo(
    const SqList* L,
    const char* algo,
    const char* dateStr,
    const char* cityOrBriname,
    SortAlgoResult* out
) {
    memset(out, 0, sizeof(*out));
    SortRowItem buf[605]; /* 1-based 临时排序区 */
    int n = 0;
    int i, j;

    if (strcmp(algo, "merge") == 0) {
        /* 第 14 关：按行业编码汇总每日总成交量，再用归并排序升序排列 */
        snprintf(out->algoName, sizeof(out->algoName), "第 14 关 · 归并排序（行业每日总成交量汇总）");
        for (i = 1; i <= L->length; i++) {
            if (strcmp(L->elem[i].briname, cityOrBriname) != 0) continue;
            for (j = 0; j < L->elem[i].detail_count; j++) {
                const stockdetail* d = &L->elem[i].detail[j];
                int k, found = -1;
                for (k = 1; k <= n; k++) {
                    if (strcmp(buf[k].date, d->date) == 0) { found = k; break; }
                }
                if (found > 0) {
                    buf[found].volume += d->volume;
                    buf[found].turnover += d->turnover;
                } else if (n < 599) {
                    n++;
                    memset(&buf[n], 0, sizeof(SortRowItem));
                    snprintf(buf[n].briname, sizeof(buf[n].briname), "%s", cityOrBriname);
                    snprintf(buf[n].date, sizeof(buf[n].date), "%s", d->date);
                    buf[n].volume = d->volume;
                    buf[n].turnover = d->turnover;
                }
            }
        }
        double t0 = GetPerfUs();
        SortRowItem tmp[605];
        if (n > 1) MergeSortRec(buf, tmp, 1, n, &out->kcn, &out->rmn);
        out->elapsedUs = GetPerfUs() - t0;
        for (i = 1; i <= n; i++) out->items[i - 1] = buf[i];
        out->count = n;
        snprintf(out->desc, sizeof(out->desc), "行业编码「%s」共汇总 %d 个交易日，归并排序按日总成交量升序输出", cityOrBriname, n);
        return;
    }

    /* 第 11 / 12 / 13 关：按日期提取（可选按城市或行业编码过滤） */
    for (i = 1; i <= L->length; i++) {
        if (strcmp(algo, "quick") == 0 && cityOrBriname[0] && strcmp(L->elem[i].city, cityOrBriname) != 0) continue;
        if (strcmp(algo, "heap") == 0 && cityOrBriname[0] && strcmp(L->elem[i].briname, cityOrBriname) != 0) continue;

        int dIdx = FindDateDetailIdx(&L->elem[i], dateStr);
        if (dIdx < 0) continue;
        if (n < 599) {
            n++;
            buf[n].stockPos = i;
            snprintf(buf[n].stockcode, sizeof(buf[n].stockcode), "%s", L->elem[i].stockcode);
            snprintf(buf[n].indusname, sizeof(buf[n].indusname), "%s", L->elem[i].indusname);
            snprintf(buf[n].briname, sizeof(buf[n].briname), "%s", L->elem[i].briname);
            snprintf(buf[n].city, sizeof(buf[n].city), "%s", L->elem[i].city);
            snprintf(buf[n].date, sizeof(buf[n].date), "%s", dateStr);
            buf[n].volume = L->elem[i].detail[dIdx].volume;
            buf[n].closeprice = L->elem[i].detail[dIdx].closeprice;
            buf[n].turnover = L->elem[i].detail[dIdx].turnover;
        }
    }

    double t0 = GetPerfUs();
    if (strcmp(algo, "insertion") == 0) {
        snprintf(out->algoName, sizeof(out->algoName), "第 11 关 · 直接插入排序（指定日期成交量升序）");
        for (i = 2; i <= n; i++) {
            out->kcn++;
            if (buf[i].volume < buf[i - 1].volume) {
                buf[0] = buf[i];
                out->rmn++;
                for (j = i - 1; j >= 1; j--) {
                    out->kcn++;
                    if (buf[0].volume < buf[j].volume) {
                        buf[j + 1] = buf[j];
                        out->rmn++;
                    } else {
                        break;
                    }
                }
                buf[j + 1] = buf[0];
                out->rmn++;
            }
        }
        for (i = 1; i <= n; i++) out->items[i - 1] = buf[i];
        out->count = n;
        snprintf(out->desc, sizeof(out->desc), "日期 %s 共筛选 %d 支有效交易股票，直接插入排序升序输出", dateStr, n);
    } else if (strcmp(algo, "quick") == 0) {
        snprintf(out->algoName, sizeof(out->algoName), "第 12 关 · 快速排序（指定日期+城市成交量升序）");
        if (n > 1) QuickSortRec(buf, 1, n, &out->kcn, &out->rmn);
        for (i = 1; i <= n; i++) out->items[i - 1] = buf[i];
        out->count = n;
        snprintf(out->desc, sizeof(out->desc), "城市「%s」在 %s 共 %d 支股票，快速排序升序输出", cityOrBriname, dateStr, n);
    } else {
        /* 第 13 关：大根堆排序，降序提取 Top 3 */
        snprintf(out->algoName, sizeof(out->algoName), "第 13 关 · 堆排序（指定日期+行业编码成交量 Top 3）");
        for (i = n / 2; i >= 1; i--) {
            HeapAdjust(buf, i, n, &out->kcn, &out->rmn);
        }
        int topK = n < 3 ? n : 3;
        int curLen = n;
        for (i = 0; i < topK; i++) {
            out->items[i] = buf[1];
            if (curLen > 1) {
                SortRowItem tmp = buf[1];
                buf[1] = buf[curLen];
                buf[curLen] = tmp;
                out->rmn += 3;
                curLen--;
                HeapAdjust(buf, 1, curLen, &out->kcn, &out->rmn);
            }
        }
        out->count = topK;
        snprintf(out->desc, sizeof(out->desc), "行业「%s」在 %s 共 %d 支股票，大根堆降序选出 Top %d", cityOrBriname, dateStr, n, topK);
    }
    out->elapsedUs = GetPerfUs() - t0;
}

/*======================================================================
 * 三、第 17~18 关：BF 规则实体识别 & 关系抽取
 *======================================================================*/

static int BFMatchPos(const char* S, const char* T, int pos) {
    int sLen = (int)strlen(S);
    int tLen = (int)strlen(T);
    if (tLen == 0) return (pos <= sLen) ? pos : -1;
    if (pos < 0 || pos + tLen > sLen) return -1;
    int i = pos, j = 0;
    while (i < sLen && j < tLen) {
        if (S[i] == T[j]) { i++; j++; }
        else { i = i - j + 1; j = 0; }
    }
    return (j == tLen) ? (i - tLen) : -1;
}

int RunBFEntityRecognition(const char* text, const char* rule, char results[][256], int maxResults) {
    if (!text || !rule || maxResults <= 0) return 0;
    int sLen = (int)strlen(text);
    int tLen = (int)strlen(rule);
    int firstStar = -1, lastStar = -1, i;
    for (i = 0; i < tLen; i++) {
        if (rule[i] == '*') {
            if (firstStar == -1) firstStar = i;
            lastStar = i;
        }
    }
    if (firstStar == -1) return 0;

    int starCount = lastStar - firstStar + 1;
    int entBytes = starCount * 3; /* UTF-8 中文每字 3 字节 */
    char prefix[256] = {0}, suffix[256] = {0};
    int preLen = firstStar;
    int sufLen = tLen - lastStar - 1;
    if (preLen >= 256 || sufLen >= 256 || entBytes >= 255) return 0;
    memcpy(prefix, rule, (size_t)preLen);
    memcpy(suffix, rule + lastStar + 1, (size_t)sufLen);

    int foundCnt = 0;
    if (preLen == 0 && sufLen > 0) {
        int sp = 0;
        while (sp <= sLen - sufLen && foundCnt < maxResults) {
            int mp = BFMatchPos(text, suffix, sp);
            if (mp == -1) break;
            if (mp >= entBytes) {
                int es = mp - entBytes, ok = 1, k;
                for (k = 0; k < starCount; k++) {
                    unsigned char b = (unsigned char)text[es + k * 3];
                    if (b < 0xE0 || b > 0xEF) { ok = 0; break; }
                }
                if (ok) {
                    memcpy(results[foundCnt], text + es, (size_t)entBytes);
                    results[foundCnt][entBytes] = '\0';
                    foundCnt++;
                }
            }
            sp = mp + 1;
        }
    } else if (preLen > 0 && sufLen == 0) {
        int sp = 0;
        while (sp <= sLen - preLen && foundCnt < maxResults) {
            int mp = BFMatchPos(text, prefix, sp);
            if (mp == -1) break;
            int es = mp + preLen;
            if (es + entBytes <= sLen) {
                int ok = 1, k;
                for (k = 0; k < starCount; k++) {
                    unsigned char b = (unsigned char)text[es + k * 3];
                    if (b < 0xE0 || b > 0xEF) { ok = 0; break; }
                }
                if (ok) {
                    memcpy(results[foundCnt], text + es, (size_t)entBytes);
                    results[foundCnt][entBytes] = '\0';
                    foundCnt++;
                }
            }
            sp = mp + 1;
        }
    } else if (preLen > 0 && sufLen > 0) {
        int sp = 0;
        while (sp <= sLen - preLen && foundCnt < maxResults) {
            int mp = BFMatchPos(text, prefix, sp);
            if (mp == -1) break;
            int es = mp + preLen;
            int ss = es + entBytes;
            if (ss + sufLen <= sLen && strncmp(text + ss, suffix, (size_t)sufLen) == 0) {
                int ok = 1, k;
                for (k = 0; k < starCount; k++) {
                    unsigned char b = (unsigned char)text[es + k * 3];
                    if (b < 0xE0 || b > 0xEF) { ok = 0; break; }
                }
                if (ok) {
                    memcpy(results[foundCnt], text + es, (size_t)entBytes);
                    results[foundCnt][entBytes] = '\0';
                    foundCnt++;
                }
            }
            sp = mp + 1;
        }
    }
    return foundCnt;
}

int RunBFRelationExtraction(
    const char* text,
    const char* entity1,
    const char* entity2,
    ExtractedTriple* outTriples,
    int maxTriples
) {
    if (!text || !entity1 || !entity2 || !entity1[0] || !entity2[0]) return 0;

    static const struct { const char* rel; const char* rules[4]; } kRules[4] = {
        { "属于行业大类", { "A行业类别为B", "A属于B", NULL, NULL } },
        { "所属机构",     { "A所属机构为B", "A的公司是B", "A隶属B", NULL } },
        { "具有注册地址", { "A位于B", "A坐落于B", "A总部在B", NULL } },
        { "主营业务为",   { "A包括B", "A专注于B", "A主营业务为B", NULL } }
    };

    int pos1[256], pos2[256];
    int c1 = 0, c2 = 0;
    int len1 = (int)strlen(entity1), len2 = (int)strlen(entity2), lenT = (int)strlen(text);

    int off = 0;
    while (off <= lenT - len1 && c1 < 256) {
        int p = BFMatchPos(text, entity1, off);
        if (p == -1) break;
        pos1[c1++] = p;
        off = p + 1;
    }
    off = 0;
    while (off <= lenT - len2 && c2 < 256) {
        int p = BFMatchPos(text, entity2, off);
        if (p == -1) break;
        pos2[c2++] = p;
        off = p + 1;
    }

    int outCnt = 0;
    int i, j, k, r;
    char pat[256];
    for (i = 0; i < c1 && outCnt < maxTriples; i++) {
        int end1 = pos1[i] + len1;
        for (j = 0; j < c2 && outCnt < maxTriples; j++) {
            if (pos2[j] < end1) continue;
            int midLen = pos2[j] - end1;
            if (midLen < 0 || midLen > 180) continue;
            pat[0] = 'A';
            memcpy(pat + 1, text + end1, (size_t)midLen);
            pat[1 + midLen] = 'B';
            pat[2 + midLen] = '\0';

            for (k = 0; k < 4 && outCnt < maxTriples; k++) {
                for (r = 0; kRules[k].rules[r] != NULL; r++) {
                    if (strcmp(pat, kRules[k].rules[r]) == 0) {
                        snprintf(outTriples[outCnt].entity1, sizeof(outTriples[outCnt].entity1), "%s", entity1);
                        snprintf(outTriples[outCnt].relation, sizeof(outTriples[outCnt].relation), "%s", kRules[k].rel);
                        snprintf(outTriples[outCnt].entity2, sizeof(outTriples[outCnt].entity2), "%s", entity2);
                        outCnt++;
                    }
                }
            }
        }
    }
    return outCnt;
}

/*======================================================================
 * 四、第 20 关：基于知识图谱的股票推荐（严格按任务书 8->0 顺序输出三元组）
 *======================================================================*/

size_t RunKGStockRecommendJson(const ALGraph* G, const char* entityName, char* outJson, size_t outSize) {
    int targetIdx = LocateVex(G, entityName);
    if (targetIdx == -1) {
        return (size_t)snprintf(outJson, outSize,
            "{\"ok\":true,\"found\":false,\"message\":\"Entity not found.\",\"stock_count\":0,\"lines\":[],\"stocks\":[]}");
    }

    int stockIndices[600];
    int stockCount = 0;
    if (G->vertices[targetIdx].entity == 0) {
        stockIndices[stockCount++] = targetIdx;
    } else {
        ArcNode* p = G->vertices[targetIdx].firstarc;
        while (p != NULL && stockCount < 600) {
            if (G->vertices[p->adjvex].entity == 0) stockIndices[stockCount++] = p->adjvex;
            p = p->nextarc;
        }
    }

    size_t pos = 0;
    char eEnt[256], eType[64];
    JsonEscape(G->vertices[targetIdx].info, eEnt, sizeof(eEnt));
    int et = G->vertices[targetIdx].entity;
    JsonEscape((et >= 0 && et < 10) ? Entity[et] : "实体", eType, sizeof(eType));

    pos += (size_t)snprintf(outJson + pos, outSize - pos,
        "{\"ok\":true,\"found\":true,\"entity\":\"%s\",\"entity_type\":\"%s\",\"stock_count\":%d,\"stocks\":[",
        eEnt, eType, stockCount);

    /* 倒序遍历恢复原始文件读入顺序，每支股票按关系 8 -> 0 顺序输出 */
    int k, rel;
    bool firstStock = true;
    for (k = stockCount - 1; k >= 0 && pos + 4096 < outSize; k--) {
        int sIdx = stockIndices[k];
        char eStock[256];
        JsonEscape(G->vertices[sIdx].info, eStock, sizeof(eStock));
        pos += (size_t)snprintf(outJson + pos, outSize - pos, "%s{\"stock\":\"%s\",\"triples\":[",
            firstStock ? "" : ",", eStock);
        firstStock = false;

        bool firstRel = true;
        for (rel = 8; rel >= 0; rel--) {
            ArcNode* arc = G->vertices[sIdx].firstarc;
            while (arc != NULL) {
                if (arc->relationship == rel) {
                    char eRel[64], eVal[2048];
                    JsonEscape(Relationship[rel], eRel, sizeof(eRel));
                    JsonEscape(G->vertices[arc->adjvex].info, eVal, sizeof(eVal));
                    pos += (size_t)snprintf(outJson + pos, outSize - pos,
                        "%s{\"rel\":\"%s\",\"val\":\"%s\"}",
                        firstRel ? "" : ",", eRel, eVal);
                    firstRel = false;
                    break;
                }
                arc = arc->nextarc;
            }
        }
        pos += (size_t)snprintf(outJson + pos, outSize - pos, "]}");
    }
    pos += (size_t)snprintf(outJson + pos, outSize - pos, "]}");
    return pos;
}
