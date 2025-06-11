// tuple.c ... functions on tuples
// part of Multi-attribute Linear-hashed Files

#include "defs.h"
#include "tuple.h"
#include "reln.h"
#include "hash.h"
#include "chvec.h"
#include "bits.h"
#include "util.h"
#include <regex.h>

// return number of bytes/chars in a tuple
int tupLength(Tuple t)
{
    return strlen(t);
}

// reads/parses next tuple in input
Tuple readTuple(Reln r, FILE *in)
{
    char line[MAXTUPLEN];
    if (fgets(line, MAXTUPLEN-1, in) == NULL)
        return NULL;
    line[strlen(line)-1] = '\0';
	// count fields
	// cheap'n'nasty parsing
    char *c; int nf = 1;
    for (c = line; *c != '\0'; c++)
        if (*c == ',') nf++;
	// invalid tuple
    if (nf != nattrs(r)) return NULL;
    return copyString(line); // needs to be free'd sometime
}

// extract values into an array of strings(数组：vals)
void tupleVals(Tuple t, char **vals)
{
    char *c = t, *c0 = t;
    int i = 0;
    for (;;) {
        while (*c != ',' && *c != '\0') c++;
        if (*c == '\0') {
			// end of tuple; add last field to vals
            vals[i++] = copyString(c0);
            break;
        } else {
			// end of next field; add to vals
            *c = '\0';
            vals[i++] = copyString(c0);
            *c = ',';
            c++; c0 = c;
        }
    }
}

// release memory used for separate attribute values
void freeVals(char **vals, int nattrs)
{
	// release memory used for each attribute
    for (int i = 0; i < nattrs; i++) free(vals[i]);
	// release memory used for pointer array
    free(vals);
}

// hash a tuple using the choice vector
// TODO【Finished】: actually use the choice vector to make the hash
Bits tupleHash(Reln r, Tuple t)
{
    char buf[MAXBITS+5];
    Count nvals = nattrs(r);
    char **vals = malloc(nvals*sizeof(char *));
    assert(vals != NULL);
    tupleVals(t, vals);

    Bits h[nvals];
    ChVecItem *cv = chvec(r);
    Bits hash = 0;

    for (int i = 0; i < nvals; i++) {
        h[i] = hash_any((unsigned char *)vals[i], strlen(vals[i]));
    }

    for (int i = 0; i < MAXBITS; i++) {
        int a = cv[i].att;
        int b = cv[i].bit;
        if (bitIsSet(h[a], b)) {
            hash = setBit(hash, i);
        }
    }
    bitsString(hash, buf);
    freeVals(vals, nvals);
    return hash;
}

// compare two tuples (allowing for "unknown" values)
// TODO: actually compare values
Bool tupleMatch(Reln r, Tuple pt, Tuple t)
{
    Count na = nattrs(r);
    char **ptvals = malloc(na * sizeof(char *));
    char **tvals = malloc(na * sizeof(char *));
    if (ptvals == NULL || tvals == NULL) {
        fprintf(stderr, "Memory allocation failed in tupleMatch\n");
        exit(1);
    }
    tupleVals(pt, ptvals); // 获得ptvals数组，里边存放的是每个pagetuple的值
    tupleVals(t, tvals); // 获得tvals数组，里边存放的是每个tuple的值
    Bool match = TRUE;
    char matchRegex[256];
    regex_t regex;

    for (int i = 0; i < na; i++) {
        if (strcmp(tvals[i], "?") == 0) {
            continue; // 任意匹配，跳过
        }

        if (strchr(tvals[i], '%') == NULL) { // 没有通配符
            if (strcmp(ptvals[i], tvals[i]) != 0) {
                match = FALSE;
                break;
            }
        } else {
            // 构建正则表达式
            int len = strlen(tvals[i]);
            int index = 0;
            matchRegex[index++] = '^'; // 开头匹配

            for (int j = 0; j < len; j++) {
                if (tvals[i][j] == '%') {
                    matchRegex[index++] = '.';
                    matchRegex[index++] = '*';
                } else {
                    matchRegex[index++] = tvals[i][j];
                }
            }
            matchRegex[index++] = '$';
            matchRegex[index] = '\0';

            // 编译正则表达式
            if (regcomp(&regex, matchRegex, REG_EXTENDED | REG_NOSUB) != 0) {
                fprintf(stderr, "Regex compilation failed for matchRegex: %s\n", matchRegex);
                match = FALSE;
                break;
            }

            // 执行匹配
            if (regexec(&regex, ptvals[i], 0, NULL, 0) != 0) {
                match = FALSE;
                regfree(&regex);
                break;
            }

            regfree(&regex); // 释放正则资源
        }
    }
    freeVals(ptvals, na);
    freeVals(tvals, na);
    return match;
}

// Count the number of '%' characters in a string
int count_oIo(char *str)
{
    char *p = str;
    int count = 0;
    while ((p = strchr(p, '%')) != NULL) {
        count++;
        p++;
    }
    return count;
}

// puts printable version of tuple in user-supplied buffer
void tupleString(Tuple t, char *buf)
{
    strcpy(buf, t);
}

// release memory used for tuple
void freeTuple(Tuple t)
{
    if (t != NULL) {
        free(t);
    }
}
