#include "postgres.h"
#include <string.h>
#include "fmgr.h"
#include "libpq/pqformat.h"
#include <stdbool.h>
#include <ctype.h>
#include "utils/builtins.h"
#include "access/hash.h"
#include <regex.h>

PG_MODULE_MAGIC;
typedef struct PostAddress
{
    int32 len;
    char addressData[FLEXIBLE_ARRAY_MEMBER];
}PostAddress;

/*****************************************************************************
 * Input/Output functions
 *****************************************************************************/

PG_FUNCTION_INFO_V1(postadd_in);
Datum
postadd_in(PG_FUNCTION_ARGS)
{
    char *input = strdup(PG_GETARG_CSTRING(0));
    if (!input) PG_RETURN_NULL(); // 防止 strdup 失败
    int input_length = strlen(input);
    PostAddress *result = (PostAddress *) palloc(VARHDRSZ + input_length);
    SET_VARSIZE(result, VARHDRSZ + input_length);
    char *detail = input, *suburb, *state, *postcode, *address = result->addressData;

    // 拆分地址字段
    if (!(suburb = strchr(detail, ','))) goto findError_postadd_in;
    *suburb++ = '\0';
    if (*suburb != ' ') goto findError_postadd_in;
    suburb++;
    if (!(state = strchr(suburb, ','))) goto findError_postadd_in;
    *state++ = '\0';
    if (*state != ' ') goto findError_postadd_in;
    state++;
    if (!(postcode = strchr(state, ' ')) || *(postcode + 1) == '\0') goto findError_postadd_in;
    *postcode++ = '\0';

    // 复制并验证字段
    strcpy(address, detail);
    if (varify_detail(detail) != 1) goto findError_postadd_in;
    address += strlen(detail) + 1;
    strcpy(address, suburb);
    if (varify_suburb(suburb) != 1) goto findError_postadd_in;
    address += strlen(suburb) + 1;
    strcpy(address, state);
    if (varify_state(state) != 1) goto findError_postadd_in;
    address += strlen(state) + 1;
    strcpy(address, postcode);
    if (varify_postcode(postcode) != 1) goto findError_postadd_in;

    free(input);
    PG_RETURN_POINTER(result);

findError_postadd_in:
    free(input);
    ereport(ERROR, (errcode(ERRCODE_INVALID_TEXT_REPRESENTATION),
                    errmsg("invalid input syntax for type %s: \"%s\"", "PostAddress", PG_GETARG_CSTRING(0))));
}

PG_FUNCTION_INFO_V1(postadd_out);
Datum
postadd_out(PG_FUNCTION_ARGS)
{
    PostAddress *a = (PostAddress *) PG_GETARG_POINTER(0);
    char *detail = a->addressData;
    char *suburb = detail + strlen(detail) + 1;
    char *state = suburb + strlen(suburb) + 1;
    char *postcode = state + strlen(state) + 1;
    PG_RETURN_CSTRING(psprintf("%s, %s, %s %s", detail, suburb, state, postcode));
}

/*****************************************************************************
 * Tool functions
 *****************************************************************************/

int varify_detail(char *detail){
    if (detail == NULL || strlen(detail) == 0) return 0;
	regex_t regex;
	int result;
    result = regcomp(&regex, "^([A-Za-z][0-9]+/)?[0-9]+ [A-Za-z]+( [A-Za-z]+)*$", REG_EXTENDED);
	if (result != 0){
        regfree(&regex);
        return 0;
    }  
	result = regexec(&regex, detail, 0, NULL, 0);
	regfree(&regex);
	return (result == 0) ? 1 : 0;
}

int varify_suburb(const char *suburb) {
    if (suburb == NULL || strlen(suburb) == 0) return 0; 
    regex_t regex;
    int result;
    result = regcomp(&regex, "^[A-Za-z]+( [A-Za-z]+)*$", REG_EXTENDED);
    if (result != 0){
        regfree(&regex);
        return 0;
    } 
    result = regexec(&regex, suburb, 0, NULL, 0);
    regfree(&regex);
    return (result == 0) ? 1 : 0; 
}

int varify_state(const char *state) {
    if (state == NULL || strlen(state) != 2) return 0;
    return (isupper(state[0]) && isupper(state[1])) ? 1 : 0; 
}

int varify_postcode(const char *postcode) {
    if (postcode == NULL || strlen(postcode) != 4) return 0;
    for (int i = 0; i < 4; i++) {
        if (!isdigit(postcode[i])) {
            return 0; 
        }
    }
    return 1; 
}

PG_FUNCTION_INFO_V1(show_postcode);
Datum
show_postcode(PG_FUNCTION_ARGS)
{
    PostAddress *a = (PostAddress *) PG_GETARG_POINTER(0);
    char *detail = a->addressData;
    char *suburb = detail + strlen(detail) + 1;
    char *state = suburb + strlen(suburb) + 1;
    char *postcode = state + strlen(state) + 1;
    PG_RETURN_TEXT_P(cstring_to_text(postcode));
}

PG_FUNCTION_INFO_V1(show_unit);
Datum
show_unit(PG_FUNCTION_ARGS)
{
    PostAddress *a = (PostAddress *) PG_GETARG_POINTER(0);
    char *detail = a->addressData;
    char *suburb = detail + strlen(detail) + 1;
    char *state = suburb + strlen(suburb) + 1;
    char *postcode = state + strlen(state) + 1;
    char *unit = strchr(detail, '/');
    if (unit != NULL)
    {
        char unit_num[10] = {0};
        strncpy(unit_num, detail, unit - detail);
        PG_RETURN_TEXT_P(cstring_to_text(unit_num));
    }
    else
    { 
        PG_RETURN_TEXT_P(cstring_to_text("NULL"));
    }
}

PG_FUNCTION_INFO_V1(show);
Datum
show(PG_FUNCTION_ARGS)
{
    PostAddress *a = (PostAddress *) PG_GETARG_POINTER(0);
    char *detail = a->addressData;
    char *suburb = detail + strlen(detail) + 1;
    char *state = suburb + strlen(suburb) + 1;
    char *unit = strchr(detail, '/');
    char *abbre_street = unit ? unit + 1 : detail;

    // 跳过开头的数字和单个空格
    while (isdigit(*abbre_street)) abbre_street++;
    if (*abbre_street == ' ') abbre_street++;

    char show_address[128] = {0};
    snprintf(show_address, sizeof(show_address), "%s, %s", abbre_street, state);
    PG_RETURN_TEXT_P(cstring_to_text(show_address));
}

/*****************************************************************************
 * Operator class for defining B-tree index
 *****************************************************************************/

static int
postadd_cmp_internal(PostAddress *a, PostAddress *b)
{
    // 提取字段
    char *a_detail = a->addressData;
    char *a_suburb = a_detail + strlen(a_detail) + 1;
    char *a_state = a_suburb + strlen(a_suburb) + 1;
    char *b_detail = b->addressData;
    char *b_suburb = b_detail + strlen(b_detail) + 1;
    char *b_state = b_suburb + strlen(b_suburb) + 1;

    // 按 state -> suburb -> streetname -> unit 顺序比较
    int result;
    if ((result = strcasecmp(a_state, b_state)) != 0) return result;
    if ((result = strcasecmp(a_suburb, b_suburb)) != 0) return result;
    
    char *a_unit = strchr(a_detail, '/');
    char *b_unit = strchr(b_detail, '/');
    char *a_street = a_unit ? a_unit + 1 : a_detail;
    char *b_street = b_unit ? b_unit + 1 : b_detail;

    if ((result = strcasecmp(a_street, b_street)) != 0) return result;

    // 处理 unit 为空的情况
    if (!a_unit && b_unit) return -1;
    if (a_unit && !b_unit) return 1;

    // 比较 unit
    return a_unit ? strncasecmp(a_detail, b_detail, a_unit - a_detail) : 0;
}

PG_FUNCTION_INFO_V1(postadd_less);
Datum
postadd_less(PG_FUNCTION_ARGS)
{
    PostAddress *a = (PostAddress *) PG_GETARG_POINTER(0);
    PostAddress *b = (PostAddress *) PG_GETARG_POINTER(1);
    PG_RETURN_BOOL(postadd_cmp_internal(a, b) < 0);
}

PG_FUNCTION_INFO_V1(postadd_less_equal);
Datum
postadd_less_equal(PG_FUNCTION_ARGS)
{
    PostAddress *a = (PostAddress *) PG_GETARG_POINTER(0);
    PostAddress *b = (PostAddress *) PG_GETARG_POINTER(1);
    PG_RETURN_BOOL(postadd_cmp_internal(a, b) <= 0);
}

PG_FUNCTION_INFO_V1(postadd_equal);
Datum
postadd_equal(PG_FUNCTION_ARGS)
{
    PostAddress *a = (PostAddress *) PG_GETARG_POINTER(0);
    PostAddress *b = (PostAddress *) PG_GETARG_POINTER(1);
    PG_RETURN_BOOL(postadd_cmp_internal(a, b) == 0);
}

PG_FUNCTION_INFO_V1(postadd_not_equal);
Datum
postadd_not_equal(PG_FUNCTION_ARGS)
{
    PostAddress *a = (PostAddress *) PG_GETARG_POINTER(0);
    PostAddress *b = (PostAddress *) PG_GETARG_POINTER(1);
    PG_RETURN_BOOL(postadd_cmp_internal(a, b) != 0);
}

PG_FUNCTION_INFO_V1(postadd_more_equal);
Datum
postadd_more_equal(PG_FUNCTION_ARGS)
{
    PostAddress *a = (PostAddress *) PG_GETARG_POINTER(0);
    PostAddress *b = (PostAddress *) PG_GETARG_POINTER(1);
    PG_RETURN_BOOL(postadd_cmp_internal(a, b) >= 0);
}

PG_FUNCTION_INFO_V1(postadd_more);
Datum
postadd_more(PG_FUNCTION_ARGS)
{
    PostAddress *a = (PostAddress *) PG_GETARG_POINTER(0);
    PostAddress *b = (PostAddress *) PG_GETARG_POINTER(1);
    PG_RETURN_BOOL(postadd_cmp_internal(a, b) > 0);
}

PG_FUNCTION_INFO_V1(postadd_compare);
Datum
postadd_compare(PG_FUNCTION_ARGS)
{
	PostAddress *a = (PostAddress *) PG_GETARG_POINTER(0);
    PostAddress *b = (PostAddress *) PG_GETARG_POINTER(1);
    int cmp_result = postadd_cmp_internal(a, b);
    PG_RETURN_INT32(cmp_result);
}

PG_FUNCTION_INFO_V1(postadd_similar);
Datum
postadd_similar(PG_FUNCTION_ARGS)
{
    PostAddress *a = (PostAddress *) PG_GETARG_POINTER(0);
    PostAddress *b = (PostAddress *) PG_GETARG_POINTER(1);
    char *a_detail = a->addressData;
    char *a_suburb = a_detail + strlen(a_detail) + 1;
    char *a_state = a_suburb + strlen(a_suburb) + 1;
    char *b_detail = b->addressData;
    char *b_suburb = b_detail + strlen(b_detail) + 1;
    char *b_state = b_suburb + strlen(b_suburb) + 1;
    PG_RETURN_BOOL(strcasecmp(a_state, b_state) == 0 && strcasecmp(a_suburb, b_suburb) == 0);
}

PG_FUNCTION_INFO_V1(postadd_not_similar);
Datum
postadd_not_similar(PG_FUNCTION_ARGS)
{
    PostAddress *a = (PostAddress *) PG_GETARG_POINTER(0);
    PostAddress *b = (PostAddress *) PG_GETARG_POINTER(1);
    char *a_detail = a->addressData;
    char *a_suburb = a_detail + strlen(a_detail) + 1;
    char *a_state = a_suburb + strlen(a_suburb) + 1;
    char *b_detail = b->addressData;
    char *b_suburb = b_detail + strlen(b_detail) + 1;
    char *b_state = b_suburb + strlen(b_suburb) + 1;
    PG_RETURN_BOOL(strcasecmp(a_state, b_state) != 0 || strcasecmp(a_suburb, b_suburb) != 0);
}

PG_FUNCTION_INFO_V1(postadd_hash);
Datum
postadd_hash(PG_FUNCTION_ARGS)
{
    PostAddress *postAddress = (PostAddress *) PG_GETARG_POINTER(0);
    int hash = 0;
    char *result;
    char *detail = postAddress->addressData;
    char *suburb = detail + strlen(detail) + 1;
    char *state = suburb + strlen(suburb) + 1;
    char *postcode = state + strlen(state) + 1;
    result = psprintf("%s, %s, %s %s", detail, suburb, state, postcode);
    hash = DatumGetUInt32(hash_any((const unsigned char *) result, strlen(result)));
    PG_RETURN_INT32(hash);
}