// select.c ... select scan functions
// part of Multi-attribute Linear-hashed Files
// Manage creating and using Selection objects

#include "defs.h"
#include "select.h"
#include "reln.h"
#include "tuple.h"
#include "bits.h"
#include "hash.h"
#include "page.h"
#include <string.h>
#include <assert.h>
#define MAXPAGES 2048

struct SelectionRep {
    Reln    rel;            // Relation info
    Bits    known;          // Known bits from query
    Bits    unknown;        // Unknown bits from query
    Page    curpage;        // Current page being scanned
    Offset  curTupIndex;    // Index of tuple in current page
    PageID *pageIds;        // List of candidate page IDs
    char   *queryString;    // Copy of original query
    int     numOfPages;     // Total number of pages
    int     curPgIndex;     // Current index in pageIds
    
};

// Utility: Safe string duplication
static char *str_copy(const char *s) {
    assert(s != NULL);
    size_t len = strlen(s) + 1;
    char *copy = malloc(len);
    assert(copy != NULL);
    memcpy(copy, s, len);
    return copy;
}

Selection startSelection(Reln r, char *q)
{
    assert(r != NULL && q != NULL);

    // Allocate and initialize Selection object
    Selection sel = malloc(sizeof(struct SelectionRep));
    assert(sel != NULL);

    sel->rel = r;
    sel->curpage = NULL;
    sel->curTupIndex = 0;
    sel->pageIds = malloc(MAXPAGES * sizeof(PageID));
    assert(sel->pageIds != NULL);
    sel->numOfPages = 0;
    sel->curPgIndex = 0;
    sel->queryString = str_copy(q);

    // Parse query into attribute values
    Count nAttrs = nattrs(r);
    char **attrVals = malloc(nAttrs * sizeof(char *));
    assert(attrVals != NULL);
    tupleVals(q, attrVals);

    // Prepare known/unknown masks
    ChVecItem *cv = chvec(r);
    Bits known = 0;
    Bits unknown = 0;

    Bool is_unknown[nAttrs];
    for (int i = 0; i < nAttrs; i++) {
        is_unknown[i] = (strcmp(attrVals[i], "?") == 0 || strchr(attrVals[i], '%') != NULL);
    }

    for (int i = 0; i < MAXCHVEC; i++) {
        int att = cv[i].att;
        int bit = cv[i].bit;
        if (is_unknown[att]) {
            unknown = setBit(unknown, i);
        } else {
            Bits attHash = hash_any((unsigned char *)attrVals[att], strlen(attrVals[att]));
            if (bitIsSet(attHash, bit)) {
                known = setBit(known, i);
            } else {
                known = unsetBit(known, i);
            }
        }
    }

    sel->known = known;
    sel->unknown = unknown;

    // Decide pages to scan
    if (unknown == ~((Bits)0)) { // All bits unknown: full scan
        Count numOfPages = nDataPages(r);
        for (PageID pid = 0; pid < numOfPages; pid++) {
            sel->pageIds[sel->numOfPages++] = pid;
        }
    } else {
        // Only need to scan selected buckets
        int nUnknownBits = 0;
        for (int i = 0; i < MAXCHVEC; i++) {
            if (bitIsSet(unknown, i)) nUnknownBits++;
        }

        int totalBbit = 1 << nUnknownBits;
        for (int cbit = 0; cbit < totalBbit; cbit++) {
            Bits fullHash = known;
            int idx = 0;
            for (int i = 0; i < MAXCHVEC; i++) {
                if (bitIsSet(unknown, i)) {
                    if ((cbit >> idx) & 1) {
                        fullHash = setBit(fullHash, i);
                    } else {
                        fullHash = unsetBit(fullHash, i);
                    }
                    idx++;
                }
            }

            // Map hash to pageID
            Bits depthVal = depth(r);
            Bits mask = (1 << depthVal) - 1;
            Bits maskNext = (1 << (depthVal + 1)) - 1;

            PageID pid;
            if ((fullHash & mask) < splitp(r)) {
                pid = fullHash & maskNext;
            } else {
                pid = fullHash & mask;
            }

            // Insert pageID if not already added
            Bool alreadyAdded = FALSE;
            for (int j = 0; j < sel->numOfPages; j++) {
                if (sel->pageIds[j] == pid) {
                    alreadyAdded = TRUE;
                    break;
                }
            }
            if (!alreadyAdded) {
                sel->pageIds[sel->numOfPages++] = pid;
            }
        }
    }

    freeVals(attrVals, nAttrs);
    return sel;
}



// Fetch the next matching tuple
Tuple getNextTuple(Selection q) {
    Reln r = q->rel;
    while (TRUE) {
        // Case 1: Current page still has tuples
        if (q->curpage != NULL && q->curTupIndex < pageNTuples(q->curpage)) {
            Tuple t = getTupleFromPage(q->curpage, q->curTupIndex);
            q->curTupIndex++;
            if (tupleMatch(r, t, q->queryString)) {
                return t;
            }
        }
        // Case 2: Current page exhausted, check overflow
        else if (q->curpage != NULL && pageOvflow(q->curpage) != NO_PAGE) {
            PageID ovpid = pageOvflow(q->curpage);
            q->curpage = getPage(ovflowFile(r), ovpid);
            q->curTupIndex = 0;
        }
        // Case 3: Move to next page ID
        else if (q->curPgIndex < q->numOfPages) {
            PageID pid = q->pageIds[q->curPgIndex++];
            q->curpage = getPage(dataFile(r), pid);
            q->curTupIndex = 0;
        }
        // Case 4: No more pages
        else {
            return NULL;
        }
    }
}

void closeSelection(Selection q)
{
    if (q == NULL) return;
    free(q->pageIds);
    free(q->queryString);
    free(q);
}

