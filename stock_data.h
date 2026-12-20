#ifndef STOCK_DATA_H
#define STOCK_DATA_H

#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <stddef.h>
#include <stdbool.h>

#define STOCK_MAXSIZE 600

/* 股票每日行情结构体（与第 1~14 关任务书定义完全一致） */
typedef struct stockdetail {
    char date[32];           /* 日期 */
    double openprice;        /* 开盘价 */
    double closeprice;       /* 收盘价 */
    double highest;          /* 最高价 */
    double lowest;           /* 最低价 */
    double volume;           /* 成交量 */
    double turnover;         /* 成交额 */
    char changerate[32];     /* 换手率 */
    char risefallrate[32];   /* 涨跌幅 */
    double risefallamount;   /* 涨跌额 */
} stockdetail;

/* 股票基本信息结构体 */
typedef struct stock {
    char stockcode[32];      /* 股票代码 */
    char indusname[64];      /* 股票简称 */
    char sname[128];         /* 英文名 */
    char briname[32];        /* 行业编码 */
    char pricate[128];       /* 一级门类（行业大类） */
    char seccate[128];       /* 二级门类（行业二级类） */
    char listexchange[64];   /* 上市交易所 */
    char wholecompany[256];  /* 公司全称（机构名称） */
    char launchdate[64];     /* 上市日期 */
    char provin[64];         /* 省份 */
    char city[64];           /* 城市 */
    char legalper[128];      /* 法人 */
    char addr[256];          /* 地址 */
    char url[128];           /* 网址 */
    char email[128];         /* 邮箱 */
    char callnum[128];       /* 电话 */
    char mainbus[1024];      /* 主营业务 */
    char scopeofbus[4096];   /* 经营范围 */

    stockdetail* detail;     /* 每日价格信息动态数组 */
    int detail_count;        /* 每日价格记录数量 */
} stock;

/* 顺序表（1-based：有效数据存储在 elem[1..length]） */
typedef struct SqList {
    stock* elem;
    int length;
} SqList;

/* 第 1 关：初始化、读取 stocks.txt 与 detail 文件夹、释放与重置 */
void StockInitList(SqList* L);
void StockFreeList(SqList* L);
void StockLoadAll(SqList* L, const char* infoFilename, const char* detailDir);
bool StockSaveToFile(const SqList* L, const char* outFilename);

/* 第 2 关：按股票简称删除并持久化到 new_stocks.txt */
bool StockDeleteByName(SqList* L, const char* indusname, stock* deletedCopy, const char* outFilename);

/* 第 3 关：按股票简称修改公司全称并持久化到 new_stocks.txt */
bool StockModifyCompany(SqList* L, const char* indusname, const char* newCompany, int* outPos, const char* outFilename);

/* JSON 序列化工具 */
size_t AppendStockJson(const stock* s, int pos1Based, bool includeDetails, int maxDetails, char* buf, size_t bufSize, size_t pos);

#endif /* STOCK_DATA_H */
