#include "fontengine/reader/CffOutlineInternal.h"

#include <float.h>
#include <math.h>

/* CFF DICT reals are decimal nibbles, independent of the process locale. */
int fe_cff_dict_real(const unsigned char *bytes, uint32_t length, uint32_t *position, double *value)
{
    char number[128];
    uint32_t count = 0u;
    uint32_t at = 0u;
    int ended = 0;
    int negative = 0;
    int exponent = 0;
    int exponent_negative = 0;
    int digits = 0;
    int fractional = 0;
    double mantissa = 0.0;
    double result;
    while (*position < length && !ended) {
        unsigned char byte = bytes[(*position)++];
        unsigned int shift;
        for (shift = 4u;; shift = 0u) {
            unsigned int nibble = (byte >> shift) & 15u;
            if (nibble == 15u) {
                if (shift == 4u && (byte & 15u) != 15u)
                    return 0;
                ended = 1;
                break;
            }
            if (nibble == 13u || count + 2u >= sizeof(number))
                return 0;
            if (nibble <= 9u)
                number[count++] = (char)('0' + nibble);
            else if (nibble == 10u)
                number[count++] = '.';
            else if (nibble == 11u || nibble == 12u) {
                number[count++] = 'E';
                if (nibble == 12u)
                    number[count++] = '-';
            } else {
                if (count != 0u)
                    return 0;
                number[count++] = '-';
            }
            if (shift == 0u)
                break;
        }
    }
    if (!ended || count == 0u)
        return 0;
    if (number[at] == '-') {
        negative = 1;
        ++at;
    }
    while (at < count && number[at] != 'E') {
        char ch = number[at++];
        if (ch == '.' && !fractional) {
            fractional = 1;
            continue;
        }
        if (ch < '0' || ch > '9' || mantissa > 1e100)
            return 0;
        mantissa = mantissa * 10.0 + (double)(ch - '0');
        ++digits;
        if (fractional)
            --exponent;
    }
    if (digits == 0)
        return 0;
    if (at < count) {
        int explicit_exponent = 0;
        ++at;
        if (at < count && number[at] == '-') {
            exponent_negative = 1;
            ++at;
        }
        if (at == count)
            return 0;
        while (at < count) {
            char ch = number[at++];
            if (ch < '0' || ch > '9' || explicit_exponent > 1000)
                return 0;
            explicit_exponent = explicit_exponent * 10 + ch - '0';
        }
        exponent += exponent_negative ? -explicit_exponent : explicit_exponent;
    }
    if (exponent < -400 || exponent > 308)
        return 0;
    result = mantissa * pow(10.0, (double)exponent);
    if (!(result <= DBL_MAX) || (mantissa != 0.0 && result == 0.0))
        return 0;
    *value = negative ? -result : result;
    return 1;
}
