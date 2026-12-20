#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "stock_data.h"
#include "kg_qa_core.h"

void StockInitList(SqList* L) {
    L->elem = (stock*)calloc(STOCK_MAXSIZE + 1, sizeof(stock));
    L->length = 0;
}

void StockFreeList(SqList* L) {
    if (L->elem != NULL) {
        int i;
        for (i = 1; i <= L->length; i++) {
            if (L->elem[i].detail != NULL) {
                free(L->elem[i].detail);
                L->elem[i].detail = NULL;
            }
        }
        free(L->elem);
        L->elem = NULL;
    }
    L->length = 0;
}

static void ReadSingleDetail(stock* s, const char* detailDir) {
    char filename[512];
    char line[1024];
    int count = 0;
    int idx = 0;

    s->detail = NULL;
    s->detail_count = 0;
    if (s->stockcode[0] == '\0') return;

    snprintf(filename, sizeof(filename), "%s/%s.txt", detailDir, s->stockcode);
    FILE* fp = fopen(filename, "rb");
    if (fp == NULL) return;

    while (fgets(line, sizeof(line), fp) != NULL) {
        int len = (int)strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = '\0';
        if (line[0] != '\0') count++;
    }
    if (count == 0) {
        fclose(fp);
        return;
    }

    s->detail = (stockdetail*)calloc((size_t)count, sizeof(stockdetail));
    s->detail_count = count;
    rewind(fp);

    while (fgets(line, sizeof(line), fp) != NULL && idx < count) {
        char* p = line;
        if (idx == 0 && (unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) {
            p += 3;
        }
        int len = (int)strlen(p);
        while (len > 0 && (p[len - 1] == '\n' || p[len - 1] == '\r')) p[--len] = '\0';
        if (p[0] == '\0') continue;

        /* 按 ';' 拆分 10 个字段：日期;开盘;收盘;最高;最低;成交量;成交额;换手率;涨跌幅;涨跌额 */
        char* fields[10] = {0};
        int f = 0;
        char* tok = p;
        while (f < 10) {
            fields[f++] = tok;
            char* semi = strchr(tok, ';');
            if (semi == NULL) break;
            *semi = '\0';
            tok = semi + 1;
        }
        if (f >= 10) {
            snprintf(s->detail[idx].date, sizeof(s->detail[idx].date), "%s", fields[0]);
            s->detail[idx].openprice = atof(fields[1]);
            s->detail[idx].closeprice = atof(fields[2]);
            s->detail[idx].highest = atof(fields[3]);
            s->detail[idx].lowest = atof(fields[4]);
            s->detail[idx].volume = atof(fields[5]);
            s->detail[idx].turnover = atof(fields[6]);
            snprintf(s->detail[idx].changerate, sizeof(s->detail[idx].changerate), "%s", fields[7]);
            snprintf(s->detail[idx].risefallrate, sizeof(s->detail[idx].risefallrate), "%s", fields[8]);
            s->detail[idx].risefallamount = atof(fields[9]);
            idx++;
        }
    }
    s->detail_count = idx;
    fclose(fp);
}

static void ParseStockField(stock* cur, const char* key, const char* val) {
    if (strcmp(key, "CODE") == 0) snprintf(cur->stockcode, sizeof(cur->stockcode), "%s", val);
    else if (strcmp(key, "股票简称") == 0) snprintf(cur->indusname, sizeof(cur->indusname), "%s", val);
    else if (strcmp(key, "英文名") == 0) snprintf(cur->sname, sizeof(cur->sname), "%s", val);
    else if (strcmp(key, "行业编码") == 0) snprintf(cur->briname, sizeof(cur->briname), "%s", val);
    else if (strcmp(key, "行业大类") == 0) snprintf(cur->pricate, sizeof(cur->pricate), "%s", val);
    else if (strcmp(key, "行业二级类") == 0) snprintf(cur->seccate, sizeof(cur->seccate), "%s", val);
    else if (strcmp(key, "上市交易所") == 0) snprintf(cur->listexchange, sizeof(cur->listexchange), "%s", val);
    else if (strcmp(key, "机构名称") == 0) snprintf(cur->wholecompany, sizeof(cur->wholecompany), "%s", val);
    else if (strcmp(key, "上市日期") == 0) snprintf(cur->launchdate, sizeof(cur->launchdate), "%s", val);
    else if (strcmp(key, "省份") == 0) snprintf(cur->provin, sizeof(cur->provin), "%s", val);
    else if (strcmp(key, "城市") == 0) snprintf(cur->city, sizeof(cur->city), "%s", val);
    else if (strcmp(key, "法人") == 0) snprintf(cur->legalper, sizeof(cur->legalper), "%s", val);
    else if (strcmp(key, "地址") == 0) snprintf(cur->addr, sizeof(cur->addr), "%s", val);
    else if (strcmp(key, "网址") == 0) snprintf(cur->url, sizeof(cur->url), "%s", val);
    else if (strcmp(key, "邮箱") == 0) snprintf(cur->email, sizeof(cur->email), "%s", val);
    else if (strcmp(key, "电话") == 0) snprintf(cur->callnum, sizeof(cur->callnum), "%s", val);
    else if (strcmp(key, "主营业务") == 0) snprintf(cur->mainbus, sizeof(cur->mainbus), "%s", val);
    else if (strcmp(key, "经营范围") == 0) snprintf(cur->scopeofbus, sizeof(cur->scopeofbus), "%s", val);
}

void StockLoadAll(SqList* L, const char* infoFilename, const char* detailDir) {
    StockFreeList(L);
    StockInitList(L);

    FILE* fp = fopen(infoFilename, "rb");
    if (fp == NULL) return;

    char line[8192];
    stock cur;
    memset(&cur, 0, sizeof(cur));
    bool hasData = false;
    bool firstLine = true;

    while (fgets(line, sizeof(line), fp) != NULL) {
        char* p = line;
        if (firstLine) {
            if ((unsigned char)p[0] == 0xEF && (unsigned char)p[1] == 0xBB && (unsigned char)p[2] == 0xBF) p += 3;
            firstLine = false;
        }
        int len = (int)strlen(p);
        while (len > 0 && (p[len - 1] == '\n' || p[len - 1] == '\r')) p[--len] = '\0';

        if (strcmp(p, "#") == 0) {
            if (hasData && L->length < STOCK_MAXSIZE) {
                L->length++;
                L->elem[L->length] = cur;
                ReadSingleDetail(&L->elem[L->length], detailDir);
            }
            memset(&cur, 0, sizeof(cur));
            hasData = false;
            continue;
        }

        char* colon = strchr(p, ':');
        if (colon != NULL) {
            *colon = '\0';
            const char* key = p;
            const char* val = colon + 1;
            ParseStockField(&cur, key, val);
            hasData = true;
        }
    }

    if (hasData && L->length < STOCK_MAXSIZE) {
        L->length++;
        L->elem[L->length] = cur;
        ReadSingleDetail(&L->elem[L->length], detailDir);
    }
    fclose(fp);
}

bool StockSaveToFile(const SqList* L, const char* outFilename) {
    FILE* fp = fopen(outFilename, "wb");
    if (fp == NULL) return false;
    int i;
    for (i = 1; i <= L->length; i++) {
        const stock* s = &L->elem[i];
        fprintf(fp, "CODE:%s\n", s->stockcode);
        fprintf(fp, "股票简称:%s\n", s->indusname);
        fprintf(fp, "英文名:%s\n", s->sname);
        fprintf(fp, "行业编码:%s\n", s->briname);
        fprintf(fp, "行业大类:%s\n", s->pricate);
        fprintf(fp, "行业二级类:%s\n", s->seccate);
        fprintf(fp, "上市交易所:%s\n", s->listexchange);
        fprintf(fp, "机构名称:%s\n", s->wholecompany);
        fprintf(fp, "上市日期:%s\n", s->launchdate);
        fprintf(fp, "省份:%s\n", s->provin);
        fprintf(fp, "城市:%s\n", s->city);
        fprintf(fp, "法人:%s\n", s->legalper);
        fprintf(fp, "地址:%s\n", s->addr);
        fprintf(fp, "网址:%s\n", s->url);
        fprintf(fp, "邮箱:%s\n", s->email);
        fprintf(fp, "电话:%s\n", s->callnum);
        fprintf(fp, "主营业务:%s\n", s->mainbus);
        fprintf(fp, "经营范围:%s\n", s->scopeofbus);
        if (i < L->length) fprintf(fp, "#\n");
    }
    fclose(fp);
    return true;
}

bool StockDeleteByName(SqList* L, const char* indusname, stock* deletedCopy, const char* outFilename) {
    int i, found = -1;
    for (i = 1; i <= L->length; i++) {
        if (strcmp(L->elem[i].indusname, indusname) == 0) {
            found = i;
            break;
        }
    }
    if (found == -1) return false;

    if (deletedCopy != NULL) {
        *deletedCopy = L->elem[found];
        deletedCopy->detail = NULL; /* 避免悬垂指针，仅保留基本信息副本 */
    }
    if (L->elem[found].detail != NULL) {
        free(L->elem[found].detail);
        L->elem[found].detail = NULL;
    }

    for (i = found; i < L->length; i++) {
        L->elem[i] = L->elem[i + 1];
    }
    memset(&L->elem[L->length], 0, sizeof(stock));
    L->length--;

    if (outFilename != NULL && outFilename[0] != '\0') {
        StockSaveToFile(L, outFilename);
    }
    return true;
}

bool StockModifyCompany(SqList* L, const char* indusname, const char* newCompany, int* outPos, const char* outFilename) {
    int i;
    for (i = 1; i <= L->length; i++) {
        if (strcmp(L->elem[i].indusname, indusname) == 0) {
            snprintf(L->elem[i].wholecompany, sizeof(L->elem[i].wholecompany), "%s", newCompany);
            if (outPos) *outPos = i;
            if (outFilename != NULL && outFilename[0] != '\0') {
                StockSaveToFile(L, outFilename);
            }
            return true;
        }
    }
    return false;
}

size_t AppendStockJson(const stock* s, int pos1Based, bool includeDetails, int maxDetails, char* buf, size_t bufSize, size_t pos) {
    char eCode[128], eIndus[256], eSname[512], eBri[128], ePri[512], eSec[512];
    char eEx[256], eComp[1024], eDate[128], eProv[256], eCity[256], eLegal[512];
    char eAddr[1024], eUrl[512], eEmail[512], eCall[512], eMain[4096], eScope[8192];

    JsonEscape(s->stockcode, eCode, sizeof(eCode));
    JsonEscape(s->indusname, eIndus, sizeof(eIndus));
    JsonEscape(s->sname, eSname, sizeof(eSname));
    JsonEscape(s->briname, eBri, sizeof(eBri));
    JsonEscape(s->pricate, ePri, sizeof(ePri));
    JsonEscape(s->seccate, eSec, sizeof(eSec));
    JsonEscape(s->listexchange, eEx, sizeof(eEx));
    JsonEscape(s->wholecompany, eComp, sizeof(eComp));
    JsonEscape(s->launchdate, eDate, sizeof(eDate));
    JsonEscape(s->provin, eProv, sizeof(eProv));
    JsonEscape(s->city, eCity, sizeof(eCity));
    JsonEscape(s->legalper, eLegal, sizeof(eLegal));
    JsonEscape(s->addr, eAddr, sizeof(eAddr));
    JsonEscape(s->url, eUrl, sizeof(eUrl));
    JsonEscape(s->email, eEmail, sizeof(eEmail));
    JsonEscape(s->callnum, eCall, sizeof(eCall));
    JsonEscape(s->mainbus, eMain, sizeof(eMain));
    JsonEscape(s->scopeofbus, eScope, sizeof(eScope));

    pos += (size_t)snprintf(buf + pos, bufSize - pos,
        "{\"pos\":%d,\"stockcode\":\"%s\",\"indusname\":\"%s\",\"sname\":\"%s\","
        "\"briname\":\"%s\",\"pricate\":\"%s\",\"seccate\":\"%s\",\"listexchange\":\"%s\","
        "\"wholecompany\":\"%s\",\"launchdate\":\"%s\",\"provin\":\"%s\",\"city\":\"%s\","
        "\"legalper\":\"%s\",\"addr\":\"%s\",\"url\":\"%s\",\"email\":\"%s\","
        "\"callnum\":\"%s\",\"mainbus\":\"%s\",\"scopeofbus\":\"%s\",\"detail_count\":%d",
        pos1Based, eCode, eIndus, eSname, eBri, ePri, eSec, eEx,
        eComp, eDate, eProv, eCity, eLegal, eAddr, eUrl, eEmail,
        eCall, eMain, eScope, s->detail_count);

    if (includeDetails) {
        pos += (size_t)snprintf(buf + pos, bufSize - pos, ",\"details\":[");
        int lim = s->detail_count;
        if (maxDetails > 0 && lim > maxDetails) lim = maxDetails;
        int i;
        for (i = 0; i < lim && pos + 512 < bufSize; i++) {
            const stockdetail* d = &s->detail[i];
            char eD[64], eCr[64], eRf[64];
            JsonEscape(d->date, eD, sizeof(eD));
            JsonEscape(d->changerate, eCr, sizeof(eCr));
            JsonEscape(d->risefallrate, eRf, sizeof(eRf));
            pos += (size_t)snprintf(buf + pos, bufSize - pos,
                "%s{\"date\":\"%s\",\"open\":%.3f,\"close\":%.3f,\"high\":%.3f,\"low\":%.3f,"
                "\"volume\":%.3f,\"turnover\":%.3f,\"changerate\":\"%s\",\"risefallrate\":\"%s\",\"risefallamount\":%.3f}",
                (i > 0 ? "," : ""), eD, d->openprice, d->closeprice, d->highest, d->lowest,
                d->volume, d->turnover, eCr, eRf, d->risefallamount);
        }
        pos += (size_t)snprintf(buf + pos, bufSize - pos, "]");
    }

    pos += (size_t)snprintf(buf + pos, bufSize - pos, "}");
    return pos;
}
