#include "inventory.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---------------------------------------------------------------- dates */

static int is_leap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

static int days_in_month(int y, int m)
{
    static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    return (m == 2 && is_leap(y)) ? 29 : days[m - 1];
}

int date_parse(const char *text, Date *out)
{
    Date d;
    int i;
    if (strlen(text) != 10) return 0;
    for (i = 0; i < 10; i++) {
        if (i == 4 || i == 7) {
            if (text[i] != '-') return 0;
        } else if (!isdigit((unsigned char)text[i])) {
            return 0;
        }
    }
    d.year = atoi(text);
    d.month = atoi(text + 5);
    d.day = atoi(text + 8);
    if (d.year < 2000 || d.year > 2100) return 0;
    if (d.month < 1 || d.month > 12) return 0;
    if (d.day < 1 || d.day > days_in_month(d.year, d.month)) return 0;
    *out = d;
    return 1;
}

void date_format(Date d, char *out, int size)
{
    snprintf(out, (size_t)size, "%04d-%02d-%02d", d.year, d.month, d.day);
}

/* Converts a calendar date to a day number, so dates can be subtracted. */
long date_to_days(Date d)
{
    long y = d.year - (d.month <= 2);
    long era = y / 400;
    long yoe = y - era * 400;
    long mp = (d.month + 9) % 12;                 /* March = 0 */
    long doy = (153 * mp + 2) / 5 + d.day - 1;
    long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

Date date_from_days(long days)
{
    long z = days + 719468;
    long era = z / 146097;
    long doe = z - era * 146097;
    long yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    long doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    long mp = (5 * doy + 2) / 153;
    Date d;
    d.day = (int)(doy - (153 * mp + 2) / 5 + 1);
    d.month = (int)(mp < 10 ? mp + 3 : mp - 9);
    d.year = (int)(yoe + era * 400 + (d.month <= 2));
    return d;
}

Date date_today(void)
{
    time_t now = time(NULL);
    struct tm *t = localtime(&now);
    Date d = {t->tm_year + 1900, t->tm_mon + 1, t->tm_mday};
    return d;
}

/* ---------------------------------------------------------------- queue */

void queue_init(Queue *q)
{
    q->front = q->rear = NULL;
    q->size = 0;
}

int queue_enqueue(Queue *q, int id)              /* O(1): add at rear */
{
    QNode *node = malloc(sizeof *node);
    if (!node) return 0;
    node->id = id;
    node->next = NULL;
    if (q->rear) q->rear->next = node;
    else q->front = node;
    q->rear = node;
    q->size++;
    return 1;
}

int queue_dequeue(Queue *q, int *id)             /* O(1): remove from front */
{
    QNode *node = q->front;
    if (!node) return 0;
    if (id) *id = node->id;
    q->front = node->next;
    if (!q->front) q->rear = NULL;
    free(node);
    q->size--;
    return 1;
}

void queue_clear(Queue *q)
{
    while (queue_dequeue(q, NULL)) { }
}

/* ---------------------------------------------------------- linked list */

void inv_init(Inventory *inv)
{
    inv->head = NULL;
    inv->count = 0;
    inv->nextId = 1;
}

void inv_free(Inventory *inv)
{
    Item *p = inv->head;
    while (p) {
        Item *next = p->next;
        free(p);
        p = next;
    }
    inv_init(inv);
}

static void append_node(Inventory *inv, Item *node)
{
    Item **link = &inv->head;
    while (*link) link = &(*link)->next;
    node->next = NULL;
    *link = node;
    inv->count++;
}

/* Commas and line breaks would damage the CSV file. */
static int valid_text(const char *s, int size)
{
    return s[0] != '\0' && (int)strlen(s) < size && !strpbrk(s, ",\r\n");
}

static int valid_fields(const char *name, const char *category, int quantity,
                        double price, int reorderLevel)
{
    return valid_text(name, NAME_LEN) && valid_text(category, CATEGORY_LEN) &&
           quantity >= 0 && quantity <= MAX_QTY &&
           price >= 0 && price <= 1e9 &&
           reorderLevel >= 0 && reorderLevel <= MAX_QTY;
}

Item *inv_add(Inventory *inv, const char *name, const char *category,
              int quantity, double price, Date expiry, int reorderLevel)
{
    Item *node;
    if (!valid_fields(name, category, quantity, price, reorderLevel)) return NULL;
    node = malloc(sizeof *node);
    if (!node) return NULL;
    node->id = inv->nextId++;
    strcpy(node->name, name);
    strcpy(node->category, category);
    node->quantity = quantity;
    node->price = price;
    node->expiry = expiry;
    node->reorderLevel = reorderLevel;
    append_node(inv, node);
    return node;
}

Item *inv_find(const Inventory *inv, int id)     /* linear search */
{
    Item *p;
    for (p = inv->head; p; p = p->next)
        if (p->id == id) return p;
    return NULL;
}

int inv_remove(Inventory *inv, int id)
{
    Item **link = &inv->head;
    while (*link) {
        if ((*link)->id == id) {
            Item *dead = *link;
            *link = dead->next;
            free(dead);
            inv->count--;
            return 1;
        }
        link = &(*link)->next;
    }
    return 0;
}

/* ------------------------------------------------- searching and sorting */

static int compare_text(const char *a, const char *b)
{
    while (*a && tolower((unsigned char)*a) == tolower((unsigned char)*b)) {
        a++;
        b++;
    }
    return tolower((unsigned char)*a) - tolower((unsigned char)*b);
}

int text_equals(const char *a, const char *b) { return compare_text(a, b) == 0; }

int text_contains(const char *text, const char *part)
{
    size_t i, n = strlen(part);
    if (n == 0) return 1;
    for (; *text; text++) {
        for (i = 0; i < n; i++)
            if (tolower((unsigned char)text[i]) != tolower((unsigned char)part[i])) break;
        if (i == n) return 1;
    }
    return 0;
}

static int compare_items(const Item *a, const Item *b, SortKey key)
{
    long diff = 0;
    switch (key) {
    case SORT_EXPIRY:   diff = date_to_days(a->expiry) - date_to_days(b->expiry); break;
    case SORT_NAME:     diff = compare_text(a->name, b->name); break;
    case SORT_QUANTITY: diff = a->quantity - b->quantity; break;
    case SORT_ID:       break;
    }
    if (diff == 0) diff = a->id - b->id;         /* tie breaker */
    return (diff > 0) - (diff < 0);
}

static Item *merge(Item *a, Item *b, SortKey key)
{
    Item head, *tail = &head;
    while (a && b) {
        if (compare_items(a, b, key) <= 0) { tail->next = a; a = a->next; }
        else                               { tail->next = b; b = b->next; }
        tail = tail->next;
    }
    tail->next = a ? a : b;
    return head.next;
}

/* Merge sort suits linked lists: O(n log n) and no random access needed. */
static Item *merge_sort(Item *head, SortKey key)
{
    Item *slow, *fast, *second;
    if (!head || !head->next) return head;
    slow = head;
    fast = head->next;
    while (fast && fast->next) {                 /* find the middle */
        slow = slow->next;
        fast = fast->next->next;
    }
    second = slow->next;
    slow->next = NULL;
    return merge(merge_sort(head, key), merge_sort(second, key), key);
}

void inv_sort(Inventory *inv, SortKey key)
{
    inv->head = merge_sort(inv->head, key);
}

/* ------------------------------------------------------------- analysis */

/* Total quantity of a product over all batches that have not expired. */
int inv_usable_stock(const Inventory *inv, const char *name, Date today)
{
    long now = date_to_days(today), total = 0;
    const Item *p;
    for (p = inv->head; p; p = p->next)
        if (text_equals(p->name, name) && date_to_days(p->expiry) >= now)
            total += p->quantity;
    return total > 2000000000L ? 2000000000 : (int)total;
}

/* An item may be used on its expiry date; it is expired from the next day. */
Status inv_status(const Inventory *inv, const Item *item, Date today)
{
    long left = date_to_days(item->expiry) - date_to_days(today);
    if (left < 0) return STATUS_EXPIRED;
    if (left <= SOON_DAYS && item->quantity > 0) return STATUS_SOON;
    if (inv_usable_stock(inv, item->name, today) <= item->reorderLevel) return STATUS_LOW;
    return STATUS_OK;
}

/* ----------------------------------------------- queue based operations */

typedef struct { long days; int id; } Ranked;

static int compare_ranked(const void *a, const void *b)
{
    const Ranked *x = a, *y = b;
    if (x->days != y->days) return x->days < y->days ? -1 : 1;
    return x->id - y->id;
}

/* Fills a queue with the batches chosen by "name" (or every batch that needs
 * attention when name is NULL), earliest expiry at the front. */
static int fill_queue(const Inventory *inv, const char *name, Date today, Queue *q)
{
    Ranked *list;
    const Item *p;
    int n = 0, i, ok = 1;

    queue_clear(q);
    if (inv->count == 0) return 1;
    list = malloc((size_t)inv->count * sizeof *list);
    if (!list) return 0;

    for (p = inv->head; p; p = p->next) {
        int wanted;
        if (name)
            wanted = text_equals(p->name, name) && p->quantity > 0 &&
                     date_to_days(p->expiry) >= date_to_days(today);
        else
            wanted = inv_status(inv, p, today) != STATUS_OK;
        if (wanted) {
            list[n].days = date_to_days(p->expiry);
            list[n].id = p->id;
            n++;
        }
    }
    qsort(list, (size_t)n, sizeof *list, compare_ranked);
    for (i = 0; i < n && ok; i++) ok = queue_enqueue(q, list[i].id);
    free(list);
    if (!ok) queue_clear(q);
    return ok;
}

void inv_build_alerts(const Inventory *inv, Date today, Queue *alerts)
{
    fill_queue(inv, NULL, today, alerts);
}

int inv_dispatch(Inventory *inv, const char *name, int quantity, Date today,
                 DispatchLine *lines, int maxLines)
{
    Queue q;
    int used = 0, id;

    if (quantity <= 0) return -1;
    if (inv_usable_stock(inv, name, today) < quantity) return 0;

    queue_init(&q);
    if (!fill_queue(inv, name, today, &q)) return -1;

    while (quantity > 0 && queue_dequeue(&q, &id)) {
        Item *item = inv_find(inv, id);
        int take = item->quantity < quantity ? item->quantity : quantity;
        item->quantity -= take;
        quantity -= take;
        if (used < maxLines) {
            lines[used].id = id;
            lines[used].taken = take;
            lines[used].left = item->quantity;
            lines[used].expiry = item->expiry;
        }
        used++;
    }
    queue_clear(&q);
    return used;
}

/* -------------------------------------------------------- file handling */

/* Writes to a temporary file first, so a failed save keeps the old data. */
int inv_save(const Inventory *inv, const char *path)
{
    char temp[512], date[16];
    const Item *p;
    FILE *f;
    int ok;

    snprintf(temp, sizeof temp, "%s.tmp", path);
    f = fopen(temp, "w");
    if (!f) return 0;
    fprintf(f, "id,name,category,quantity,price,expiry,reorder_level\n");
    for (p = inv->head; p; p = p->next) {
        date_format(p->expiry, date, sizeof date);
        fprintf(f, "%d,%s,%s,%d,%.2f,%s,%d\n", p->id, p->name, p->category,
                p->quantity, p->price, date, p->reorderLevel);
    }
    ok = !ferror(f);
    if (fclose(f) != 0) ok = 0;
    if (!ok) { remove(temp); return 0; }
#ifdef _WIN32
    remove(path);                                /* Windows will not overwrite */
#endif
    return rename(temp, path) == 0;
}

int inv_load(Inventory *inv, const char *path, int *skippedLines)
{
    char line[256];
    FILE *f = fopen(path, "r");
    int skipped = 0, first = 1;

    if (skippedLines) *skippedLines = 0;
    if (!f) return 0;
    inv_free(inv);

    while (fgets(line, sizeof line, f)) {
        char name[NAME_LEN], category[CATEGORY_LEN], date[11];
        int id, quantity, reorder, end = 0;
        double price;
        Date expiry;
        Item *item;

        if (first) { first = 0; continue; }      /* header row */
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] == '\0') continue;

        if (sscanf(line, "%d,%31[^,],%19[^,],%d,%lf,%10[^,],%d%n",
                   &id, name, category, &quantity, &price, date, &reorder, &end) != 7 ||
            line[end] != '\0' || id <= 0 || id >= 1000000000 || inv_find(inv, id) ||
            !date_parse(date, &expiry)) {
            skipped++;
            continue;
        }
        item = inv_add(inv, name, category, quantity, price, expiry, reorder);
        if (!item) { skipped++; continue; }
        item->id = id;
    }
    fclose(f);

    inv->nextId = 1;
    {
        const Item *p;
        for (p = inv->head; p; p = p->next)
            if (p->id >= inv->nextId) inv->nextId = p->id + 1;
    }
    if (skippedLines) *skippedLines = skipped;
    return 1;
}
