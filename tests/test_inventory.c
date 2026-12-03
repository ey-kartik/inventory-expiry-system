#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/inventory.h"

static Date after(Date today, int days) { return date_from_days(date_to_days(today) + days); }

int main(void)
{
    Inventory inv, copy;
    Queue q;
    DispatchLine lines[8];
    Date today, d;
    int id, skipped;
    long n;
    FILE *f;

    /* dates */
    assert(date_parse("2028-02-29", &d));
    assert(!date_parse("2027-02-29", &d));
    assert(!date_parse("2027-13-01", &d));
    assert(!date_parse("27-1-1", &d));
    assert(date_parse("1970-01-01", &d) == 0);
    for (n = 10957; n < 47000; n++) assert(date_to_days(date_from_days(n)) == n);
    assert(date_parse("2026-12-03", &today));

    /* queue is first in, first out */
    queue_init(&q);
    assert(!queue_dequeue(&q, &id));
    queue_enqueue(&q, 1);
    queue_enqueue(&q, 2);
    assert(queue_dequeue(&q, &id) && id == 1);
    assert(queue_dequeue(&q, &id) && id == 2);
    assert(q.size == 0 && q.front == NULL && q.rear == NULL);

    /* list: add, reject bad input, find */
    inv_init(&inv);
    assert(inv_add(&inv, "Milk", "Dairy", 10, 30, after(today, 40), 5));   /* 1 */
    assert(inv_add(&inv, "Milk", "Dairy", 4, 30, after(today, 2), 5));     /* 2 */
    assert(inv_add(&inv, "milk", "Dairy", 7, 30, after(today, -1), 5));    /* 3 expired */
    assert(inv_add(&inv, "Bread", "Bakery", 2, 40, after(today, 90), 5));  /* 4 low */
    assert(inv_add(&inv, "Rice", "Grocery", 50, 60, after(today, 300), 5));/* 5 ok */
    assert(!inv_add(&inv, "a,b", "x", 1, 1, today, 1));
    assert(!inv_add(&inv, "x", "y", -1, 1, today, 1));
    assert(inv.count == 5 && inv_find(&inv, 4) && !inv_find(&inv, 99));

    /* status */
    assert(inv_status(&inv, inv_find(&inv, 3), today) == STATUS_EXPIRED);
    assert(inv_status(&inv, inv_find(&inv, 2), today) == STATUS_SOON);
    assert(inv_status(&inv, inv_find(&inv, 4), today) == STATUS_LOW);
    assert(inv_status(&inv, inv_find(&inv, 5), today) == STATUS_OK);
    assert(inv_usable_stock(&inv, "MILK", today) == 14);

    /* alerts: earliest expiry first */
    inv_build_alerts(&inv, today, &q);
    assert(q.size == 3);
    queue_dequeue(&q, &id); assert(id == 3);
    queue_dequeue(&q, &id); assert(id == 2);
    queue_dequeue(&q, &id); assert(id == 4);

    /* dispatch: first expired first out, expired stock never issued */
    assert(inv_dispatch(&inv, "Milk", 15, today, lines, 8) == 0);
    assert(inv_find(&inv, 2)->quantity == 4);
    assert(inv_dispatch(&inv, "Milk", 0, today, lines, 8) == -1);
    assert(inv_dispatch(&inv, "milk", 6, today, lines, 8) == 2);
    assert(lines[0].id == 2 && lines[0].taken == 4 && lines[0].left == 0);
    assert(lines[1].id == 1 && lines[1].taken == 2 && lines[1].left == 8);
    assert(inv_find(&inv, 3)->quantity == 7);

    /* sorting */
    inv_sort(&inv, SORT_EXPIRY);   assert(inv.head->id == 3);
    inv_sort(&inv, SORT_NAME);     assert(inv.head->id == 4);
    inv_sort(&inv, SORT_QUANTITY); assert(inv.head->id == 2);
    inv_sort(&inv, SORT_ID);       assert(inv.head->id == 1);

    /* search */
    assert(text_contains("Basmati Rice", "rice") && !text_contains("Rice", "rices"));

    /* removal, including head and tail */
    assert(inv_remove(&inv, 1) && inv_remove(&inv, 5) && !inv_remove(&inv, 5));
    assert(inv.count == 3);

    /* save and load */
    inv_init(&copy);
    assert(inv_save(&inv, "test_data.csv"));
    assert(inv_save(&inv, "test_data.csv"));                 /* overwrite works */
    assert(inv_load(&copy, "test_data.csv", &skipped));
    assert(skipped == 0 && copy.count == 3 && copy.nextId == 5);
    assert(strcmp(inv_find(&copy, 4)->name, "Bread") == 0);

    /* damaged lines are skipped, not loaded */
    f = fopen("test_data.csv", "a");
    fputs("garbage\n9,X,Y,1,1,2027-99-99,1\n4,Dup,Y,1,1,2027-01-01,1\n", f);
    fclose(f);
    assert(inv_load(&copy, "test_data.csv", &skipped));
    assert(skipped == 3 && copy.count == 3);
    assert(!inv_load(&copy, "no_such_file.csv", &skipped));
    remove("test_data.csv");

    queue_clear(&q);
    inv_free(&inv);
    inv_free(&copy);
    puts("All tests passed.");
    return 0;
}
