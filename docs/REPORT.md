# Project Report: Inventory and Expiry Management System

**Project number:** 27
**Group members and entry numbers:** _fill in_

## 1. Problem
Shops, pharmacies and canteens lose money and risk safety when stock expires unnoticed,
or when newer stock is sold before older stock. This application tracks stock batch by
batch, warns early and always issues the batch that expires first.

## 2. Data structures and why they suit the problem

### Singly linked list (inventory)
Each node is one batch. The number of batches is not known in advance, and batches are
added and removed often. A linked list grows one node at a time and removes a node by
changing one pointer, without shifting other records. The cost is that finding a batch
by ID takes linear time, which is acceptable for a small inventory.

### Queue (alerts and dispatch)
A linked queue with `front` and `rear` pointers gives O(1) enqueue and dequeue.
- **Alerts:** batches needing attention are enqueued in expiry order, so the front is
  always the most urgent. The user handles the front or moves it to the rear.
- **Dispatch (FEFO):** usable batches of a product are enqueued earliest expiry first and
  dequeued until the requested quantity is filled.

The queue is FIFO. It serves the most urgent batch first only because the batches are
sorted before they are enqueued; it is not a priority queue.

## 3. Algorithms
| Operation | Method | Time |
|---|---|---|
| Add batch | append at tail of list | O(n) |
| Find or delete by ID | linear search | O(n) |
| Search by name or category | substring match | O(n x name length) |
| Sort inventory | recursive merge sort on the list | O(n log n) |
| Enqueue / dequeue | linked queue | O(1) |
| Build alert queue | status check of every batch, then sort | O(n^2) |
| Dispatch k batches | stock check, sort, dequeue | O(n log n + k x n) |

Merge sort was chosen because it only follows `next` pointers and needs no random access.
Building alerts is O(n^2) because the low-stock check adds up all batches of a product.
A hash table of product totals would reduce this and is a possible improvement.

## 4. Additional programming concepts
Searching, sorting, recursion, file handling (CSV with a temporary file for safe saving),
input validation and error handling, modular programming (logic separate from GUI) and
data visualization (bar chart).

## 5. Rules used
- An item can be used on its expiry date and is expired from the next day.
- "Expiring" means 30 days or fewer remain.
- Low stock compares the total unexpired quantity of a product with its limit.
- A dispatch is all or nothing, and never uses expired stock.

## 6. Testing
`tests/test_inventory.c` checks dates (including leap years), queue order, list insertion
and removal, status rules, alert order, FEFO dispatch, all sort keys, and saving and
loading, including damaged lines.

## 7. Limitations and future work
Single user, ASCII text only, no commas in names, fixed window size. Possible additions:
hash table for lookup, a heap-based priority queue, barcode input and dispatch history.

## 8. Viva preparation
- Why not an array? Fixed size or reallocation, and deletion shifts elements.
- How does `inv_remove` handle the head? It uses a pointer to the link (`Item **`), so the
  head and middle nodes are handled by the same code.
- How does merge sort find the middle? A slow pointer moves one node while a fast one moves two.
- Why does dequeue reset `rear`? When the queue becomes empty `rear` would point to freed memory.
- Why are only IDs queued? The list stays the single owner of each record.
