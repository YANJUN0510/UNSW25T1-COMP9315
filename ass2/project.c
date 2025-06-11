// project.c ... project scan functions
// part of Multi-attribute Linear-hashed Files
// Manage creating and using Projection objects
// Last modified by Xiangjun Zai, Mar 2025

#include "defs.h"
#include "project.h"
#include "reln.h"
#include "tuple.h"
#include "util.h"
#include <string.h>
#include <assert.h>
#include <stdlib.h>

// Projection object structure
struct ProjectionRep {
    Reln  rel;   // Relation info
    int  *attrs; // Selected attribute indexes (0-based)
    Count size;  // Number of attributes selected
};
// Utility: safer string copy
static char *str_copy(const char *s)
{
    size_t len = strlen(s) + 1;
    char *copy = malloc(len);
    assert(copy != NULL);
    memcpy(copy, s, len);
    return copy;
}

// Create a Projection object based on a string of attribute indexes
Projection startProjection(Reln r, char *attrstr)
{
    assert(r != NULL && attrstr != NULL);

    Projection proj = malloc(sizeof(struct ProjectionRep));
    assert(proj != NULL);

    proj->rel = r;

    // Special case: select all attributes ("*")
    if (strcmp(attrstr, "*") == 0) {
        proj->size = nattrs(r);
        proj->attrs = malloc(proj->size * sizeof(int));
        assert(proj->attrs != NULL);
        for (int i = 0; i < proj->size; i++) {
            proj->attrs[i] = i;
        }
        return proj;
    }

    // Normal case: specific attributes
    char *s = str_copy(attrstr); // safer copy
    assert(s != NULL);

    // First pass: count number of attributes
    int count = 0;
    for (char *tok = strtok(s, ","); tok != NULL; tok = strtok(NULL, ",")) {
        count++;
    }
    free(s);

    proj->size = count;
    proj->attrs = malloc(count * sizeof(int));
    assert(proj->attrs != NULL);

    // Second pass: fill attributes
    s = str_copy(attrstr);
    assert(s != NULL);

    int i = 0;
    for (char *tok = strtok(s, ","); tok != NULL; tok = strtok(NULL, ",")) {
        int idx = atoi(tok) - 1; // 1-based to 0-based
        assert(idx >= 0 && idx < nattrs(r)); // Ensure valid attribute
        proj->attrs[i++] = idx;
    }
    free(s);

    return proj;
}

// Project a tuple onto selected attributes
void projectTuple(Projection p, Tuple t, char *buf)
{
    assert(p != NULL && t != NULL && buf != NULL);

    Count nAttrsInTuple = nattrs(p->rel);
    char **vals = malloc(nAttrsInTuple * sizeof(char *));
    assert(vals != NULL);

    tupleVals(t, vals);

    buf[0] = '\0'; // Clear output buffer

    for (int i = 0; i < p->size; i++) {
        int attr_idx = p->attrs[i];
        assert(attr_idx >= 0 && attr_idx < nAttrsInTuple);
        if (vals[attr_idx] != NULL) {
            strcat(buf, vals[attr_idx]);
        }
        if (i != p->size - 1) {
            strcat(buf, ",");
        }
    }

    freeVals(vals, nAttrsInTuple);
}

// Free the Projection object
void closeProjection(Projection p)
{
    if (p == NULL) return;
    free(p->attrs);
    free(p);
}

