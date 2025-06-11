// page.h ... interface to functions on Pages
// part of Multi-attribute Linear-hashed Files
// See pages.c for descriptions of Page type and functions
// Last modified by John Shepherd, July 2019

#ifndef PAGE_H
#define PAGE_H 1

typedef struct PageRep *Page;

#include "defs.h"
#include "tuple.h"

Page newPage();
PageID addPage(FILE *);
Page getPage(FILE *, PageID);
// 往文件上写page
Status putPage(FILE *, PageID, Page);
// 往page上写数据
Status addToPage(Page, Tuple);
// 获取page
char *pageData(Page);
// 获取page的tuple
Count pageNTuples(Page);
// 获取overflow page
Offset pageOvflow(Page);
void pageSetOvflow(Page, PageID);
Count pageFreeSpace(Page);
Tuple getTupleFromPage(Page p, int which);


#endif
