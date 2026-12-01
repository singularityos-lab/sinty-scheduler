#define _GNU_SOURCE
#include <locale.h>
#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

static int digit(unsigned char value, int hex)
{
    if (value >= '0' && value <= '9')
        return 1;
    return hex && ((value >= 'a' && value <= 'f') || (value >= 'A' && value <= 'F'));
}

static int copy_number(char *buffer, const unsigned char *text, size_t count)
{
    const size_t start = text[0] == '+' || text[0] == '-';
    const int hex = count - start >= 2 && text[start] == '0' &&
        (text[start + 1] == 'x' || text[start + 1] == 'X');
    size_t written = 0;
    for (size_t i = 0; i < count; ++i) {
        const unsigned char value = text[i];
        if (value == '_') {
            if (i == 0 || i + 1 == count || !digit(text[i - 1], hex) || !digit(text[i + 1], hex))
                return 0;
            continue;
        }
        if (value == 0 || value == '(' || value == ')' || (value >= 9 && value <= 13))
            return 0;
        buffer[written++] = (char) value;
    }
    buffer[written] = 0;
    return 1;
}

double sinty_scheduler_number(const unsigned char *text, size_t count)
{
    char small[64];
    if (!count || count == SIZE_MAX)
        return 0;
    char *buffer = count < sizeof(small) ? small : malloc(count + 1);
    if (!buffer)
        return 0;
    double value = 0;
    if (copy_number(buffer, text, count)) {
        locale_t locale = newlocale(LC_NUMERIC_MASK, "C", NULL);
        if (locale) {
            char *end;
            const double parsed = strtod_l(buffer, &end, locale);
            if (end != buffer && *end == 0)
                value = isnan(parsed) ? NAN : parsed;
            freelocale(locale);
        }
    }
    if (buffer != small)
        free(buffer);
    return value;
}
