// reln.c ... functions on Relations
// part of Multi-attribute Linear-hashed Files
// Credit: John Shepherd
// Last modified by Xiangjun Zai, Mar 2025

#include "defs.h"
#include "reln.h"
#include "page.h"
#include "tuple.h"
#include "chvec.h"
#include "bits.h"
#include "hash.h"

#define HEADERSIZE (3*sizeof(Count)+sizeof(Offset))

struct RelnRep {
	Count  nattrs; // number of attributes
	Count  depth;  // depth of main data file
	Offset sp;     // split pointer
    Count  npages; // number of main data pages
    Count  ntups;  // total number of tuples
	ChVec  cv;     // choice vector
	char   mode;   // open for read/write
	FILE  *info;   // handle on info file
	FILE  *data;   // handle on data file
	FILE  *ovflow; // handle on ovflow file
};

Count nDataPages(Reln r)
{
    return r->npages;
}
// create a new relation (three files)
static Bool insertTupleIntoPage(Reln r, Page page, PageID pageID, Tuple t);
static void redistributeTuples(Reln r, Tuple *tupleArray, Count nTuples,
    PageID splitPageID, PageID newPageID,
    Page splitPage, Page newPage);
static Tuple *extractTuples(Page pg);
static Bool handleOverflowInsert(Reln r, PageID pid, Page mainPage, Tuple t);

Status newRelation(char *name, Count nattrs, Count npages, Count d, char *cv)
{
    char fname[MAXFILENAME];
	Reln r = malloc(sizeof(struct RelnRep));
	r->nattrs = nattrs; r->depth = d; r->sp = 0;
	r->npages = npages; r->ntups = 0; r->mode = 'w';
	assert(r != NULL);
	if (parseChVec(r, cv, r->cv) != OK) return ~OK;
	sprintf(fname,"%s.info",name);
	r->info = fopen(fname,"w");
	assert(r->info != NULL);
	sprintf(fname,"%s.data",name);
	r->data = fopen(fname,"w");
	assert(r->data != NULL);
	sprintf(fname,"%s.ovflow",name);
	r->ovflow = fopen(fname,"w");
	assert(r->ovflow != NULL);
	int i;
	for (i = 0; i < npages; i++) addPage(r->data);
	closeRelation(r);
	return 0;
}

// check whether a relation already exists

Bool existsRelation(char *name)
{
	char fname[MAXFILENAME];
	sprintf(fname,"%s.info",name);
	FILE *f = fopen(fname,"r");
	if (f == NULL)
		return FALSE;
	else {
		fclose(f);
		return TRUE;
	}
}

// set up a relation descriptor from relation name
// open files, reads information from rel.info

Reln openRelation(char *name, char *mode)
{
	Reln r;
	r = malloc(sizeof(struct RelnRep));
	assert(r != NULL);
	char fname[MAXFILENAME];
	sprintf(fname,"%s.info",name);
	r->info = fopen(fname,mode);
	assert(r->info != NULL);
	sprintf(fname,"%s.data",name);
	r->data = fopen(fname,mode);
	assert(r->data != NULL);
	sprintf(fname,"%s.ovflow",name);
	r->ovflow = fopen(fname,mode);
	assert(r->ovflow != NULL);
	// Naughty: assumes Count and Offset are the same size
	int n = fread(r, sizeof(Count), 5, r->info);
	assert(n == 5);
	n = fread(r->cv, sizeof(ChVecItem), MAXCHVEC, r->info);
	assert(n == MAXCHVEC);
	r->mode = (mode[0] == 'w' || mode[1] =='+') ? 'w' : 'r';
	return r;
}

// release files and descriptor for an open relation
// copy latest information to .info file

void closeRelation(Reln r)
{
	// make sure updated global data is put in info
	// Naughty: assumes Count and Offset are the same size
	if (r->mode == 'w') {
		fseek(r->info, 0, SEEK_SET);
		// write out core relation info (#attr,#pages,d,sp)
		int n = fwrite(r, sizeof(Count), 5, r->info);
		assert(n == 5);
		// write out choice vector
		n = fwrite(r->cv, sizeof(ChVecItem), MAXCHVEC, r->info);
		assert(n == MAXCHVEC);
	}
	fclose(r->info);
	fclose(r->data);
	fclose(r->ovflow);
	free(r);
}

// insert a new tuple into a relation
// returns index of bucket where inserted
// - index always refers to a primary data page
// - the actual insertion page may be either a data page or an overflow page
// returns NO_PAGE if insert fails completely
// Add a tuple to the relation, handling overflow pages and splitting if necessary

PageID addToRelation(Reln r, Tuple t)
{
    Bits hash = tupleHash(r, t);
    PageID pid = (r->depth == 0) ? 0 : getLower(hash, r->depth);

    if (pid < r->sp) {
        pid = getLower(hash, r->depth + 1);
    }

    Page mainPage = getPage(r->data, pid);

    // Try inserting into main page
    if (addToPage(mainPage, t) == OK) {
        putPage(r->data, pid, mainPage);
        r->ntups++;
        goto check_split;
    }

    // Main page full, handle overflow
    if (!handleOverflowInsert(r, pid, mainPage, t)) {
        return NO_PAGE;
    }

    r->ntups++;

check_split:
    // Check if we need to split
    Count pageCapacity = PAGESIZE / (10 * r->nattrs);
    if (r->ntups % pageCapacity == 0) {
        divid_Buf(r);
    }

    return pid;
}

// 辅助函数：处理 Overflow 插入逻辑
static Bool handleOverflowInsert(Reln r, PageID pid, Page mainPage, Tuple t)
{
    PageID ovflowID = pageOvflow(mainPage);

    if (ovflowID == NO_PAGE) {
        // No overflow yet, create one
        PageID newOvflowID = addPage(r->ovflow);
        pageSetOvflow(mainPage, newOvflowID);
        putPage(r->data, pid, mainPage);

        Page newOvflowPage = getPage(r->ovflow, newOvflowID);
        if (addToPage(newOvflowPage, t) != OK) return FALSE;
        putPage(r->ovflow, newOvflowID, newOvflowPage);
        return TRUE;
    }

    free(mainPage);

    Page prevPage = NULL;
    PageID prevPageID = NO_PAGE;

    // Traverse overflow chain
    while (ovflowID != NO_PAGE) {
        Page ovflowPage = getPage(r->ovflow, ovflowID);
        if (addToPage(ovflowPage, t) == OK) {
            putPage(r->ovflow, ovflowID, ovflowPage);
            if (prevPage) free(prevPage);
            return TRUE;
        }

        if (prevPage) free(prevPage);
        prevPage = ovflowPage;
        prevPageID = ovflowID;
        ovflowID = pageOvflow(ovflowPage);
    }

    // All overflow pages full, create a new one
    assert(prevPage != NULL);
    PageID newOvflowID = addPage(r->ovflow);
    Page newOvflowPage = getPage(r->ovflow, newOvflowID);

    if (addToPage(newOvflowPage, t) != OK) return FALSE;
    
    putPage(r->ovflow, newOvflowID, newOvflowPage);
    pageSetOvflow(prevPage, newOvflowID);
    putPage(r->ovflow, prevPageID, prevPage);
    free(prevPage);

    return TRUE;
}

void divid_Buf(Reln r)
{
    // First split special case
    if (r->depth == 0 && r->sp == 0) {
        addPage(r->data);
        r->npages++;
    }

    PageID splitPageID = r->sp;
    PageID newPageID = (1 << r->depth) + splitPageID;

    while (newPageID >= r->npages) {
        addPage(r->data);
        r->npages++;
    }

    Page oldSplitPage = getPage(r->data, splitPageID);
    Page targetNewPage = getPage(r->data, newPageID);
    PageID oldOverflowID = pageOvflow(oldSplitPage);

    // 提取所有Tuple
    Tuple *tupleArray = extractTuples(oldSplitPage);
    Count nTuples = pageNTuples(oldSplitPage);

    // 清空旧页面
    free(oldSplitPage);
    oldSplitPage = newPage();
    if (oldOverflowID != NO_PAGE) {
        pageSetOvflow(oldSplitPage, oldOverflowID);
    }

    // 重新分配Tuple
    redistributeTuples(r, tupleArray, nTuples, splitPageID, newPageID, oldSplitPage, targetNewPage);

    free(tupleArray);

    putPage(r->data, splitPageID, oldSplitPage);
    putPage(r->data, newPageID, targetNewPage);

    // Update split pointer
    r->sp++;
    if (r->sp == (1 << r->depth)) {
        r->depth++;
        r->sp = 0;
    }
}

// 辅助函数：提取所有Tuple
static Tuple *extractTuples(Page pg)
{
    Count nTuples = pageNTuples(pg);
    Tuple *tuples = malloc(nTuples * sizeof(Tuple));
    assert(tuples != NULL);

    char *c = pageData(pg);
    for (int i = 0; i < nTuples; i++) {
        tuples[i] = copyString(c);
        c += strlen(c) + 1;
    }

    return tuples;
}

// 辅助函数：根据hash重新分发Tuple
static void redistributeTuples(Reln r, Tuple *tupleArray, Count nTuples,
                                PageID splitPageID, PageID newPageID,
                                Page splitPage, Page newPage)
{
    for (int i = 0; i < nTuples; i++) {
        Tuple t = tupleArray[i];
        Bits h = tupleHash(r, t);
        PageID destPageID = getLower(h, r->depth + 1);

        if (destPageID == newPageID) {
            if (!insertTupleIntoPage(r, newPage, newPageID, t)) {
                newPage = getPage(r->data, newPageID); // reload
            }
        } else {
            if (!insertTupleIntoPage(r, splitPage, splitPageID, t)) {
                splitPage = getPage(r->data, splitPageID); // reload
            }
        }

        free(t);
    }
}

// 辅助函数：往页面插入Tuple，如果满了则分裂
static Bool insertTupleIntoPage(Reln r, Page page, PageID pageID, Tuple t)
{
    if (addToPage(page, t) == OK) {
        return TRUE;
    }

    // page满了，创建溢出页
    PageID ovflowID = addPage(r->ovflow);
    pageSetOvflow(page, ovflowID);
    putPage(r->data, pageID, page);

    Page newOvflowPage = getPage(r->ovflow, ovflowID);
    addToPage(newOvflowPage, t);
    putPage(r->ovflow, ovflowID, newOvflowPage);

    return FALSE;
}





// external interfaces for Reln data

FILE *dataFile(Reln r) { return r->data; }
FILE *ovflowFile(Reln r) { return r->ovflow; }
Count nattrs(Reln r) { return r->nattrs; }
Count npages(Reln r) { return r->npages; }
Count ntuples(Reln r) { return r->ntups; }
Count depth(Reln r)  { return r->depth; }
Count splitp(Reln r) { return r->sp; }
ChVecItem *chvec(Reln r)  { return r->cv; }


// displays info about open Reln

void relationStats(Reln r)
{
	printf("Global Info:\n");
	printf("#attrs:%d  #pages:%d  #tuples:%d  d:%d  sp:%d\n",
	       r->nattrs, r->npages, r->ntups, r->depth, r->sp);
	printf("Choice vector\n");
	printChVec(r->cv);
	printf("Bucket Info:\n");
	printf("%-4s %s\n","#","Info on pages in bucket");
	printf("%-4s %s\n","","(pageID,#tuples,freebytes,ovflow)");
	for (Offset pid = 0; pid < r->npages; pid++) {
		printf("[%2d]  ",pid);
		Page p = getPage(r->data, pid);
		Count ntups = pageNTuples(p);
		Count space = pageFreeSpace(p);
		Offset ovid = pageOvflow(p);
		printf("(d%d,%d,%d,%d)",pid,ntups,space,ovid);
		free(p);
		while (ovid != NO_PAGE) {
			Offset curid = ovid;
			p = getPage(r->ovflow, ovid);
			ntups = pageNTuples(p);
			space = pageFreeSpace(p);
			ovid = pageOvflow(p);
			printf(" -> (ov%d,%d,%d,%d)",curid,ntups,space,ovid);
			free(p);
		}
		putchar('\n');
	}
}
