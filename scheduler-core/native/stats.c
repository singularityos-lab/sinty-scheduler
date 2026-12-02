#include <glib.h>
#include <stdint.h>

int64_t sinty_scheduler_stat_lookup(GHashTable *totals, const unsigned char *key)
{
    return (intptr_t) g_hash_table_lookup(totals, key);
}

void sinty_scheduler_stat_record(GHashTable *totals, unsigned char *key, int64_t value)
{
    g_hash_table_insert(totals, key, (void *) (intptr_t) value);
}
