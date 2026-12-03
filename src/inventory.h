/* Inventory and Expiry Management System - data structures and logic.
 * This module has no GUI code, so it can be tested on its own. */
#ifndef INVENTORY_H
#define INVENTORY_H

#define NAME_LEN     32
#define CATEGORY_LEN 20
#define SOON_DAYS    30      /* "expiring soon" window in days */
#define MAX_QTY      1000000

typedef struct { int year, month, day; } Date;

/* One batch of stock = one node of the singly linked list. */
typedef struct Item {
    int    id;
    char   name[NAME_LEN];
    char   category[CATEGORY_LEN];
    int    quantity;
    double price;            /* price per unit */
    Date   expiry;
    int    reorderLevel;     /* low-stock limit */
    struct Item *next;
} Item;

typedef struct { Item *head; int count; int nextId; } Inventory;

/* FIFO queue of item IDs, built from linked nodes. */
typedef struct QNode { int id; struct QNode *next; } QNode;
typedef struct { QNode *front, *rear; int size; } Queue;

typedef enum { STATUS_EXPIRED, STATUS_SOON, STATUS_LOW, STATUS_OK } Status;
typedef enum { SORT_EXPIRY, SORT_NAME, SORT_QUANTITY, SORT_ID } SortKey;

/* One line of the result of a dispatch (stock issue). */
typedef struct { int id; int taken; int left; Date expiry; } DispatchLine;

/* dates */
int  date_parse(const char *text, Date *out);          /* "YYYY-MM-DD"; 1 = valid */
void date_format(Date d, char *out, int size);
long date_to_days(Date d);                             /* days since 1970-01-01 */
Date date_from_days(long days);
Date date_today(void);

/* queue */
void queue_init(Queue *q);
int  queue_enqueue(Queue *q, int id);                  /* 0 if out of memory */
int  queue_dequeue(Queue *q, int *id);                 /* 0 if empty */
void queue_clear(Queue *q);

/* linked list */
void  inv_init(Inventory *inv);
void  inv_free(Inventory *inv);
Item *inv_add(Inventory *inv, const char *name, const char *category,
              int quantity, double price, Date expiry, int reorderLevel);
Item *inv_find(const Inventory *inv, int id);
int   inv_remove(Inventory *inv, int id);

/* searching, sorting, analysis */
int    text_contains(const char *text, const char *part);     /* ignores case */
int    text_equals(const char *a, const char *b);             /* ignores case */
void   inv_sort(Inventory *inv, SortKey key);                 /* recursive merge sort */
int    inv_usable_stock(const Inventory *inv, const char *name, Date today);
Status inv_status(const Inventory *inv, const Item *item, Date today);

/* queue based operations */
void inv_build_alerts(const Inventory *inv, Date today, Queue *alerts);
/* First-Expired-First-Out issue of stock. Returns the number of batches used,
 * 0 if there is not enough usable stock (nothing is changed), -1 on bad input
 * or lack of memory. */
int  inv_dispatch(Inventory *inv, const char *name, int quantity, Date today,
                  DispatchLine *lines, int maxLines);

/* file handling (CSV) */
int inv_save(const Inventory *inv, const char *path);              /* 1 = success */
int inv_load(Inventory *inv, const char *path, int *skippedLines); /* 0 = cannot open */

#endif
