/* Colorful graphical interface, drawn with raylib. */
#include "raylib.h"
#include "inventory.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define WIDTH   1200
#define HEIGHT  720
#define SIDEBAR 220
#define ROW_H   40
#define DATA_FILE "inventory.csv"
#define MAX_LINES 10

/* ---------------------------------------------------------------- colors */
#define C(r, g, b) ((Color){r, g, b, 255})
#define K_BG      C(241, 243, 251)
#define K_NAVY    C(35, 31, 84)
#define K_INK     C(31, 36, 58)
#define K_MUTED   C(108, 114, 138)
#define K_LINE    C(222, 225, 238)
#define K_VIOLET  C(108, 77, 230)
#define K_BLUE    C(33, 134, 235)
#define K_RED     C(226, 61, 83)
#define K_ORANGE  C(240, 140, 20)
#define K_PINK    C(214, 66, 160)
#define K_GREEN   C(26, 160, 110)

typedef enum { PAGE_DASHBOARD, PAGE_INVENTORY, PAGE_FORM, PAGE_DISPATCH, PAGE_ALERTS, PAGE_COUNT } Page;

typedef struct { char text[40]; int max; } Field;
enum { F_NAME, F_CATEGORY, F_QUANTITY, F_PRICE, F_EXPIRY, F_REORDER,
       F_SEARCH, F_PRODUCT, F_ISSUE, F_COUNT };

static Inventory inv;
static Queue alerts;
static Date today;
static Font regular, bold;
static Page page = PAGE_DASHBOARD;
static Field fields[F_COUNT];
static int focus = -1;
static int selected = 0, editing = 0, confirmDelete = 0, scroll = 0;
static int canSave = 1;
static SortKey sortKey = SORT_EXPIRY;
static char message[200] = "";
static Color messageColor;
static double messageUntil = 0;
static DispatchLine issued[MAX_LINES];
static int issuedCount = 0;

/* ------------------------------------------------------- drawing helpers */

static void text(const char *s, float x, float y, float size, Color color)
{
    DrawTextEx(regular, s, (Vector2){x, y}, size, 0, color);
}

static void title(const char *s, float x, float y, float size, Color color)
{
    DrawTextEx(bold, s, (Vector2){x, y}, size, 0, color);
}

static float width_of(Font f, const char *s, float size)
{
    return MeasureTextEx(f, s, size, 0).x;
}

static void panel(Rectangle r, Color color)
{
    float shortSide = r.width < r.height ? r.width : r.height;
    DrawRectangleRounded(r, 20.0f / shortSide, 8, color);
}

static int hovered(Rectangle r) { return CheckCollisionPointRec(GetMousePosition(), r); }

static int clicked(Rectangle r) { return hovered(r) && IsMouseButtonPressed(MOUSE_BUTTON_LEFT); }

static int button(Rectangle r, const char *label, Color color)
{
    panel(r, hovered(r) ? ColorBrightness(color, 0.18f) : color);
    title(label, r.x + (r.width - width_of(bold, label, 18)) / 2, r.y + (r.height - 18) / 2, 18, WHITE);
    return clicked(r);
}

static void badge(Status status, float x, float y)
{
    static const char *names[] = {"EXPIRED", "EXPIRING", "LOW STOCK", "OK"};
    Color colors[] = {K_RED, K_ORANGE, K_PINK, K_GREEN};
    panel((Rectangle){x, y, 104, 24}, colors[status]);
    title(names[status], x + (104 - width_of(bold, names[status], 14)) / 2, y + 5, 14, WHITE);
}

static void notify(const char *s, Color color)
{
    snprintf(message, sizeof message, "%s", s);
    messageColor = color;
    messageUntil = GetTime() + 4.0;
}

/* ---------------------------------------------------------- text fields */

static void set_field(int i, const char *value)
{
    snprintf(fields[i].text, (size_t)fields[i].max + 1, "%s", value);
}

static void input(int i, Rectangle r, const char *label, const char *hint)
{
    Field *f = &fields[i];
    if (label) title(label, r.x, r.y - 24, 16, K_INK);
    if (clicked(r)) focus = i;
    panel(r, focus == i ? K_VIOLET : K_LINE);
    panel((Rectangle){r.x + 2, r.y + 2, r.width - 4, r.height - 4}, WHITE);
    if (f->text[0]) text(f->text, r.x + 12, r.y + (r.height - 19) / 2, 19, K_INK);
    else text(hint, r.x + 12, r.y + (r.height - 18) / 2, 18, K_MUTED);
    if (focus == i && ((int)(GetTime() * 2) % 2 == 0))
        DrawRectangle((int)(r.x + 13 + width_of(regular, f->text, 19)), (int)r.y + 10, 2, (int)r.height - 20, K_VIOLET);
}

static void type_into_focus(void)
{
    int c, len;
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) focus = -1;   /* input() may refocus */
    while ((c = GetCharPressed()) > 0) {
        if (focus < 0 || c < 32 || c > 126 || c == ',') continue;
        len = (int)strlen(fields[focus].text);
        if (len < fields[focus].max) {
            fields[focus].text[len] = (char)c;
            fields[focus].text[len + 1] = '\0';
        }
        if (focus == F_SEARCH) scroll = 0;
    }
    if (focus >= 0 && (IsKeyPressed(KEY_BACKSPACE) || IsKeyPressedRepeat(KEY_BACKSPACE))) {
        len = (int)strlen(fields[focus].text);
        if (len > 0) fields[focus].text[len - 1] = '\0';
    }
    if (IsKeyPressed(KEY_TAB)) {
        if (page == PAGE_FORM) focus = (focus < F_NAME || focus >= F_REORDER) ? F_NAME : focus + 1;
        if (page == PAGE_DISPATCH) focus = focus == F_PRODUCT ? F_ISSUE : F_PRODUCT;
    }
}

static int parse_int(const char *s, int *out)
{
    char *end;
    long v = strtol(s, &end, 10);
    if (end == s || *end || v < 0 || v > MAX_QTY) return 0;
    *out = (int)v;
    return 1;
}

static int parse_price(const char *s, double *out)
{
    char *end;
    double v = strtod(s, &end);
    if (end == s || *end || !(v >= 0 && v <= 1e9)) return 0;
    *out = v;
    return 1;
}

/* -------------------------------------------------------------- actions */

static void save(void)
{
    if (!canSave) notify("Saving is off: the data file could not be backed up.", K_RED);
    else if (!inv_save(&inv, DATA_FILE)) notify("Could not save inventory.csv!", K_RED);
}

static void data_changed(void)
{
    inv_sort(&inv, sortKey);
    inv_build_alerts(&inv, today, &alerts);
    save();
}

static void go(Page next)
{
    page = next;
    focus = -1;
    scroll = 0;
    confirmDelete = 0;
}

static void open_form(const Item *item)
{
    int i;
    char buf[40];
    for (i = F_NAME; i <= F_REORDER; i++) fields[i].text[0] = '\0';
    editing = item ? item->id : 0;
    if (item) {
        set_field(F_NAME, item->name);
        set_field(F_CATEGORY, item->category);
        snprintf(buf, sizeof buf, "%d", item->quantity);       set_field(F_QUANTITY, buf);
        snprintf(buf, sizeof buf, "%.2f", item->price);        set_field(F_PRICE, buf);
        date_format(item->expiry, buf, sizeof buf);            set_field(F_EXPIRY, buf);
        snprintf(buf, sizeof buf, "%d", item->reorderLevel);   set_field(F_REORDER, buf);
    }
    go(PAGE_FORM);
    focus = F_NAME;
}

static void submit_form(void)
{
    int quantity, reorder;
    double price;
    Date expiry;
    Item *item;

    if (!fields[F_NAME].text[0] || !fields[F_CATEGORY].text[0]) { notify("Enter a name and a category.", K_RED); return; }
    if (!parse_int(fields[F_QUANTITY].text, &quantity)) { notify("Quantity must be a whole number (0 to 1000000).", K_RED); return; }
    if (!parse_price(fields[F_PRICE].text, &price)) { notify("Price must be a number, for example 25.50", K_RED); return; }
    if (!date_parse(fields[F_EXPIRY].text, &expiry)) { notify("Expiry date must be a real date written as YYYY-MM-DD.", K_RED); return; }
    if (!parse_int(fields[F_REORDER].text, &reorder)) { notify("Low-stock limit must be a whole number.", K_RED); return; }

    if (editing && (item = inv_find(&inv, editing)) != NULL) {
        snprintf(item->name, NAME_LEN, "%.31s", fields[F_NAME].text);
        snprintf(item->category, CATEGORY_LEN, "%.19s", fields[F_CATEGORY].text);
        item->quantity = quantity;
        item->price = price;
        item->expiry = expiry;
        item->reorderLevel = reorder;
        notify("Item updated.", K_GREEN);
    } else {
        item = inv_add(&inv, fields[F_NAME].text, fields[F_CATEGORY].text, quantity, price, expiry, reorder);
        if (!item) { notify("Could not add the item.", K_RED); return; }
        notify("Item added.", K_GREEN);
    }
    selected = item->id;
    data_changed();
    open_form(NULL);
    go(PAGE_INVENTORY);
}

static void submit_dispatch(void)
{
    int quantity, used;
    char buf[160];

    issuedCount = 0;
    if (!fields[F_PRODUCT].text[0] || !parse_int(fields[F_ISSUE].text, &quantity) || quantity == 0) {
        notify("Enter a product name and a quantity above 0.", K_RED);
        return;
    }
    used = inv_dispatch(&inv, fields[F_PRODUCT].text, quantity, today, issued, MAX_LINES);
    if (used > 0) {
        issuedCount = used < MAX_LINES ? used : MAX_LINES;
        snprintf(buf, sizeof buf, "Issued %d unit(s) from %d batch(es).", quantity, used);
        data_changed();
        notify(buf, K_GREEN);
        fields[F_ISSUE].text[0] = '\0';
    } else if (used == 0) {
        snprintf(buf, sizeof buf, "Not enough stock: only %d usable unit(s).",
                 inv_usable_stock(&inv, fields[F_PRODUCT].text, today));
        notify(buf, K_RED);
    } else {
        notify("Dispatch failed.", K_RED);
    }
}

/* ---------------------------------------------------------------- pages */

static void table_header(float y)
{
    static const char *heads[] = {"ID", "Name", "Category", "Qty", "Price", "Expiry", "Days left", "Status"};
    static const int x[] = {252, 300, 560, 700, 770, 860, 980, 1064};
    int i;
    panel((Rectangle){240, y, 940, 34}, K_NAVY);
    for (i = 0; i < 8; i++) title(heads[i], (float)x[i], y + 9, 15, WHITE);
}

static void table_row(const Item *p, float y, int stripe)
{
    Rectangle r = {240, y, 940, ROW_H - 2};
    char buf[40];
    long left = date_to_days(p->expiry) - date_to_days(today);

    panel(r, p->id == selected && page == PAGE_INVENTORY ? C(221, 212, 255)
             : stripe ? C(248, 249, 254) : WHITE);
    snprintf(buf, sizeof buf, "%d", p->id);          text(buf, 252, y + 10, 17, K_MUTED);
    BeginScissorMode(300, (int)y, 250, ROW_H);       title(p->name, 300, y + 10, 17, K_INK);      EndScissorMode();
    BeginScissorMode(560, (int)y, 134, ROW_H);       text(p->category, 560, y + 10, 17, K_INK);   EndScissorMode();
    snprintf(buf, sizeof buf, "%d", p->quantity);    text(buf, 700, y + 10, 17, K_INK);
    BeginScissorMode(770, (int)y, 86, ROW_H);
    snprintf(buf, sizeof buf, "%.2f", p->price);     text(buf, 770, y + 10, 17, K_INK);
    EndScissorMode();
    date_format(p->expiry, buf, sizeof buf);         text(buf, 860, y + 10, 17, K_INK);
    snprintf(buf, sizeof buf, "%ld", left);          text(buf, 980, y + 10, 17, left < 0 ? K_RED : K_INK);
    if (p->quantity == 0 && left >= 0 && inv_status(&inv, p, today) == STATUS_OK) {
        panel((Rectangle){1064, y + 7, 104, 24}, K_MUTED);      /* batch is used up */
        title("USED UP", 1087, y + 12, 14, WHITE);
    } else {
        badge(inv_status(&inv, p, today), 1064, y + 7);
    }
}

static void stat_card(float x, const char *label, int value, Color color)
{
    char buf[16];
    panel((Rectangle){x, 90, 220, 110}, color);
    DrawCircle((int)x + 180, 125, 24, Fade(WHITE, 0.2f));
    snprintf(buf, sizeof buf, "%d", value);
    title(buf, x + 20, 108, 46, WHITE);
    text(label, x + 20, 165, 18, WHITE);
}

static void page_dashboard(void)
{
    int counts[4] = {0}, n = 0, i, j, others = 0;
    double value = 0, loss = 0;
    struct { char name[CATEGORY_LEN]; long qty; } cat[8], tmp;
    long max = 1;
    Queue preview;
    const Item *p;
    char buf[96];
    Color bar[] = {K_VIOLET, K_BLUE, K_GREEN, K_ORANGE, K_PINK, K_RED, C(0, 160, 175), C(150, 110, 70)};

    for (p = inv.head; p; p = p->next) {
        Status s = inv_status(&inv, p, today);
        counts[s]++;
        if (s == STATUS_EXPIRED) loss += p->quantity * p->price;
        else value += p->quantity * p->price;
        for (i = 0; i < n; i++)
            if (text_equals(cat[i].name, p->category)) break;
        if (i == n && n < 8) { snprintf(cat[n].name, CATEGORY_LEN, "%s", p->category); cat[n++].qty = 0; }
        if (i < n) cat[i].qty += p->quantity;
        else others += p->quantity;
    }
    for (i = 0; i < n; i++)                       /* selection sort, largest first */
        for (j = i + 1; j < n; j++)
            if (cat[j].qty > cat[i].qty) { tmp = cat[i]; cat[i] = cat[j]; cat[j] = tmp; }
    for (i = 0; i < n; i++)
        if (cat[i].qty > max) max = cat[i].qty;

    stat_card(240, "Total batches", inv.count, K_VIOLET);
    stat_card(480, "Expired", counts[STATUS_EXPIRED], K_RED);
    stat_card(720, "Expiring in 30 days", counts[STATUS_SOON], K_ORANGE);
    stat_card(960, "Low stock", counts[STATUS_LOW], K_PINK);

    panel((Rectangle){240, 220, 460, 480}, WHITE);
    title("Units by category", 260, 238, 22, K_INK);
    for (i = 0; i < n; i++) {
        float y = 284.0f + i * 48;
        float w = 240.0f * cat[i].qty / max;
        BeginScissorMode(260, (int)y, 112, 30); text(cat[i].name, 260, y + 5, 17, K_INK); EndScissorMode();
        panel((Rectangle){380, y, w < 6 ? 6 : w, 28}, bar[i]);
        snprintf(buf, sizeof buf, "%ld", cat[i].qty);
        title(buf, 388 + (w < 6 ? 6 : w), y + 6, 16, K_INK);
    }
    if (others) { snprintf(buf, sizeof buf, "Other categories: %d units", others); text(buf, 260, 670, 15, K_MUTED); }

    panel((Rectangle){720, 220, 460, 110}, WHITE);
    title("Usable stock value", 740, 236, 17, K_MUTED);
    snprintf(buf, sizeof buf, "Rs %.2f", value);   title(buf, 740, 262, 30, K_GREEN);
    snprintf(buf, sizeof buf, "Lost to expiry: Rs %.2f", loss); text(buf, 740, 300, 16, K_RED);

    panel((Rectangle){720, 346, 460, 354}, WHITE);
    title("Needs attention first", 740, 362, 22, K_INK);
    queue_init(&preview);
    inv_build_alerts(&inv, today, &preview);
    for (i = 0; i < 6; i++) {
        int id;
        float y = 402.0f + i * 48;
        if (!queue_dequeue(&preview, &id)) break;
        p = inv_find(&inv, id);
        BeginScissorMode(740, (int)y, 300, 44);
        title(p->name, 740, y, 18, K_INK);
        date_format(p->expiry, buf, sizeof buf);
        text(TextFormat("Qty %d   Expiry %s", p->quantity, buf), 740, y + 22, 15, K_MUTED);
        EndScissorMode();
        badge(inv_status(&inv, p, today), 1056, y + 8);
    }
    if (i == 0) text("Everything looks good.", 740, 406, 18, K_GREEN);
    queue_clear(&preview);
}

static void page_inventory(void)
{
    static const char *names[] = {"Expiry", "Name", "Quantity", "ID"};
    const int visible = 12;
    int i, matches = 0, row = 0;
    const Item *p;
    Item *chosen;

    input(F_SEARCH, (Rectangle){240, 86, 360, 42}, NULL, "Search name or category...");
    title("Sort by", 624, 98, 16, K_MUTED);
    for (i = 0; i < 4; i++)
        if (button((Rectangle){694.0f + i * 122, 86, 114, 42}, names[i], (int)sortKey == i ? K_VIOLET : C(160, 165, 190))) {
            sortKey = (SortKey)i;
            inv_sort(&inv, sortKey);
            scroll = 0;
        }

    for (p = inv.head; p; p = p->next)
        if (text_contains(p->name, fields[F_SEARCH].text) || text_contains(p->category, fields[F_SEARCH].text))
            matches++;
    scroll -= (int)GetMouseWheelMove();
    if (IsKeyPressed(KEY_DOWN)) scroll++;
    if (IsKeyPressed(KEY_UP)) scroll--;
    if (scroll > matches - visible) scroll = matches - visible;
    if (scroll < 0) scroll = 0;

    table_header(142);
    for (p = inv.head; p; p = p->next) {
        float y;
        if (!text_contains(p->name, fields[F_SEARCH].text) && !text_contains(p->category, fields[F_SEARCH].text))
            continue;
        if (row >= scroll && row < scroll + visible) {
            y = 180.0f + (row - scroll) * ROW_H;
            table_row(p, y, row % 2);
            if (clicked((Rectangle){240, y, 940, ROW_H - 2})) { selected = p->id; confirmDelete = 0; }
        }
        row++;
    }
    if (matches == 0) text("No matching items.", 260, 196, 19, K_MUTED);

    text(TextFormat("%d batch(es) shown. Scroll with the mouse wheel; click a row to select it.", matches), 240, 674, 16, K_MUTED);
    chosen = inv_find(&inv, selected);
    if (chosen) {
        if (button((Rectangle){920, 664, 110, 40}, "Edit", K_BLUE)) { open_form(chosen); return; }
        if (button((Rectangle){1040, 664, 140, 40}, confirmDelete ? "Confirm?" : "Delete", K_RED)) {
            if (confirmDelete) {
                inv_remove(&inv, selected);
                selected = 0;
                confirmDelete = 0;
                data_changed();
                notify("Item deleted.", K_GREEN);
            } else {
                confirmDelete = 1;
            }
        }
    }
}

static void page_form(void)
{
    panel((Rectangle){240, 90, 940, 520}, WHITE);
    title(editing ? TextFormat("Edit batch #%d", editing) : "Add a new batch", 270, 112, 24, K_VIOLET);
    input(F_NAME,     (Rectangle){270, 190, 420, 46}, "Product name", "e.g. Amul Milk 1L");
    input(F_CATEGORY, (Rectangle){730, 190, 420, 46}, "Category", "e.g. Dairy");
    input(F_QUANTITY, (Rectangle){270, 290, 420, 46}, "Quantity", "e.g. 20");
    input(F_PRICE,    (Rectangle){730, 290, 420, 46}, "Price per unit (Rs)", "e.g. 64");
    input(F_EXPIRY,   (Rectangle){270, 390, 420, 46}, "Expiry date", "YYYY-MM-DD");
    input(F_REORDER,  (Rectangle){730, 390, 420, 46}, "Low-stock limit", "e.g. 5");

    text("Tab moves to the next box. Enter saves. Commas are not allowed.", 270, 462, 16, K_MUTED);
    if (button((Rectangle){270, 510, 200, 52}, editing ? "Save changes" : "Add item", K_GREEN) || IsKeyPressed(KEY_ENTER)) {
        submit_form();
        return;
    }
    if (button((Rectangle){490, 510, 140, 52}, editing ? "Cancel" : "Clear", C(130, 136, 160))) {
        int wasEditing = editing;
        open_form(NULL);
        if (wasEditing) go(PAGE_INVENTORY);
    }
}

static void page_dispatch(void)
{
    int i;
    char date[16];

    panel((Rectangle){240, 90, 940, 200}, WHITE);
    title("Issue stock: First Expired, First Out", 270, 110, 24, K_VIOLET);
    text("Batches that expire first are queued first. Expired stock is never issued.", 270, 142, 17, K_MUTED);
    input(F_PRODUCT, (Rectangle){270, 204, 420, 46}, "Product name (exact)", "e.g. Milk 1L");
    input(F_ISSUE,   (Rectangle){730, 204, 200, 46}, "Quantity", "e.g. 15");
    if (button((Rectangle){950, 204, 200, 46}, "Dispatch", K_GREEN) || IsKeyPressed(KEY_ENTER)) submit_dispatch();

    panel((Rectangle){240, 306, 940, 394}, WHITE);
    if (issuedCount > 0) {
        title("Last dispatch (queue order)", 270, 324, 20, K_INK);
        for (i = 0; i < issuedCount; i++) {
            float y = 362.0f + i * 32;
            date_format(issued[i].expiry, date, sizeof date);
            DrawCircle(282, (int)y + 10, 12, K_VIOLET);
            title(TextFormat("%d", i + 1), i < 9 ? 278 : 274, y + 2, 15, WHITE);
            text(TextFormat("Batch #%d    expiry %s    took %d    left %d",
                            issued[i].id, date, issued[i].taken, issued[i].left), 306, y, 18, K_INK);
        }
    } else {
        const Item *p;
        int row = 0;
        title("Products in stock (click one to choose it)", 270, 324, 20, K_INK);
        for (p = inv.head; p && row < 18; p = p->next) {
            const Item *q;
            int usable = inv_usable_stock(&inv, p->name, today);
            for (q = inv.head; q != p && !text_equals(q->name, p->name); q = q->next) { }
            if (q != p || usable == 0) continue;          /* list each name once */
            Rectangle r = {270.0f + (row % 2) * 450, 362.0f + (row / 2) * 36, 430, 30};
            panel(r, hovered(r) ? C(221, 212, 255) : K_BG);
            BeginScissorMode((int)r.x, (int)r.y, 330, 30); text(p->name, r.x + 12, r.y + 6, 17, K_INK); EndScissorMode();
            title(TextFormat("%d", usable), r.x + 350, r.y + 6, 17, K_GREEN);
            if (clicked(r)) { set_field(F_PRODUCT, p->name); focus = F_ISSUE; }
            row++;
        }
    }
    if (issuedCount > 0 && button((Rectangle){1010, 320, 150, 36}, "Show products", K_BLUE)) issuedCount = 0;
}

static void page_alerts(void)
{
    const QNode *node;
    const Item *front = NULL;
    int i = 0, id;
    char date[16];

    text(TextFormat("Alert queue: %d waiting. The most urgent batch is at the front.", alerts.size), 240, 92, 18, K_INK);
    if (button((Rectangle){1040, 82, 140, 40}, "Rebuild", K_BLUE)) inv_build_alerts(&inv, today, &alerts);

    if (!alerts.front) {
        panel((Rectangle){240, 140, 940, 120}, WHITE);
        title("No alerts waiting.", 270, 186, 24, K_GREEN);
        return;
    }
    front = inv_find(&inv, alerts.front->id);

    for (node = alerts.front; node && i < 8; node = node->next, i++) {
        const Item *p = inv_find(&inv, node->id);
        float y = 138.0f + i * 62;
        long left;
        Status s;
        if (!p) continue;
        s = inv_status(&inv, p, today);
        left = date_to_days(p->expiry) - date_to_days(today);
        date_format(p->expiry, date, sizeof date);
        panel((Rectangle){240, y, 940, 54}, i == 0 ? C(255, 243, 214) : WHITE);
        DrawRectangle(240, (int)y + 8, 6, 38, s == STATUS_EXPIRED ? K_RED : s == STATUS_SOON ? K_ORANGE : K_PINK);
        title(i == 0 ? "FRONT" : TextFormat("#%d", i + 1), 262, y + 18, 16, K_MUTED);
        BeginScissorMode(340, (int)y, 270, 54); title(p->name, 340, y + 16, 20, K_INK); EndScissorMode();
        if (s == STATUS_EXPIRED) text(TextFormat("Expired %ld day(s) ago (%s)", -left, date), 630, y + 17, 17, K_RED);
        else if (s == STATUS_SOON) text(TextFormat("Expires in %ld day(s) (%s)", left, date), 630, y + 17, 17, K_INK);
        else text(TextFormat("Only %d usable unit(s) left", inv_usable_stock(&inv, p->name, today)), 630, y + 17, 17, K_INK);
        badge(s, 1060, y + 15);
    }

    if (!front) { queue_dequeue(&alerts, NULL); return; }
    if (button((Rectangle){240, 650, 260, 48},
               inv_status(&inv, front, today) == STATUS_EXPIRED ? "Discard expired batch" : "Mark front as seen", K_VIOLET)) {
        if (inv_status(&inv, front, today) == STATUS_EXPIRED) {
            queue_dequeue(&alerts, &id);
            inv_remove(&inv, id);
            save();
            notify("Expired batch removed from inventory.", K_GREEN);
        } else {
            queue_dequeue(&alerts, NULL);
        }
    } else if (button((Rectangle){516, 650, 200, 48}, "Move to rear", C(130, 136, 160))) {
        queue_dequeue(&alerts, &id);
        queue_enqueue(&alerts, id);
    }
}

/* ----------------------------------------------------------------- frame */

static void sidebar(void)
{
    static const char *labels[] = {"Dashboard", "Inventory", "Add Item", "Dispatch", "Alerts"};
    Color accent[] = {K_VIOLET, K_BLUE, K_GREEN, K_ORANGE, K_RED};
    char date[16];
    int i;

    DrawRectangle(0, 0, SIDEBAR, HEIGHT, K_NAVY);
    title("StockSafe", 24, 24, 30, WHITE);
    text("Inventory & Expiry", 24, 58, 16, C(185, 180, 235));
    for (i = 0; i < PAGE_COUNT; i++) {
        Rectangle r = {14, 108.0f + i * 58, SIDEBAR - 28, 48};
        int active = (int)page == i;
        if (active || hovered(r)) panel(r, active ? accent[i] : Fade(WHITE, 0.12f));
        DrawCircle(38, (int)r.y + 24, 7, active ? WHITE : accent[i]);
        title(labels[i], 58, r.y + 14, 19, WHITE);
        if (i == PAGE_ALERTS && alerts.size > 0) {
            DrawCircle(184, (int)r.y + 24, 14, active ? WHITE : K_RED);
            const char *n = TextFormat("%d", alerts.size > 99 ? 99 : alerts.size);
            title(n, 184 - width_of(bold, n, 14) / 2, r.y + 17, 14, active ? K_RED : WHITE);
        }
        if (clicked(r)) {
            if (i == PAGE_FORM) open_form(NULL);
            else go((Page)i);
        }
    }
    date_format(today, date, sizeof date);
    text("Today", 24, 650, 15, C(185, 180, 235));
    title(date, 24, 672, 20, WHITE);
}

static void frame(void)
{
    static const char *headings[] = {"Dashboard", "Inventory", "Item Details", "Dispatch", "Expiry & Stock Alerts"};
    Page current;
    Date now = date_today();

    if (date_to_days(now) != date_to_days(today)) {     /* the date changed */
        today = now;
        inv_build_alerts(&inv, today, &alerts);
    }
    type_into_focus();

    BeginDrawing();
    ClearBackground(K_BG);
    sidebar();
    current = page;
    title(headings[current], 240, 26, 32, K_INK);
    switch (current) {
    case PAGE_DASHBOARD: page_dashboard(); break;
    case PAGE_INVENTORY: page_inventory(); break;
    case PAGE_FORM:      page_form();      break;
    case PAGE_DISPATCH:  page_dispatch();  break;
    default:             page_alerts();    break;
    }
    if (GetTime() < messageUntil) {
        float w = width_of(bold, message, 17) + 32;
        panel((Rectangle){1180 - w, 24, w, 42}, messageColor);
        title(message, 1196 - w, 36, 17, WHITE);
    }
    EndDrawing();
}

/* ----------------------------------------------------------------- setup */

static void add_sample(const char *name, const char *cat, int qty, double price, int days, int low)
{
    inv_add(&inv, name, cat, qty, price, date_from_days(date_to_days(today) + days), low);
}

static void load_data(void)
{
    int skipped = 0;
    if (inv_load(&inv, DATA_FILE, &skipped)) {
        if (skipped > 0) {               /* keep a copy before the next save */
            char *original = LoadFileText(DATA_FILE);
            canSave = original && SaveFileText(DATA_FILE ".bak", original);
            if (original) UnloadFileText(original);
            notify(TextFormat("%d damaged line(s) skipped. Backup: inventory.csv.bak", skipped), K_RED);
        }
        return;
    }
    if (FileExists(DATA_FILE)) {         /* present but unreadable: do not overwrite */
        canSave = 0;
        notify("inventory.csv cannot be read. Saving is off.", K_RED);
        return;
    }
    /* first run: sample data, dated relative to today */
    add_sample("Milk 1L",        "Dairy",    12, 64,   3, 10);
    add_sample("Milk 1L",        "Dairy",    30, 64,   9, 10);
    add_sample("Curd 500g",      "Dairy",     8, 45,  -2,  5);
    add_sample("Brown Bread",    "Bakery",   15, 50,   2,  6);
    add_sample("Paracetamol",    "Medicine",120,  2, 400, 40);
    add_sample("Cough Syrup",    "Medicine",  4, 95, 150,  8);
    add_sample("ORS Sachet",     "Medicine", 60, 20,  25, 15);
    add_sample("Basmati Rice",   "Grocery",  40,110, 365, 10);
    add_sample("Tomato Ketchup", "Grocery",  18, 130, 75,  5);
    add_sample("Orange Juice",   "Beverage", 22, 110, -6,  8);
    add_sample("Cold Coffee",    "Beverage", 35, 40,  60, 10);
    add_sample("Potato Chips",   "Snacks",    3, 20, 120, 10);
    save();
}

/* Fonts are optional: raylib's built-in font is used if the files are missing. */
static Font load_font(const char *path)
{
    Font f = FileExists(path) ? LoadFontEx(path, 48, NULL, 0) : GetFontDefault();
    if (f.texture.id != GetFontDefault().texture.id) {
        GenTextureMipmaps(&f.texture);
        SetTextureFilter(f.texture, TEXTURE_FILTER_TRILINEAR);
    }
    return f;
}

void gui_run(void)
{
    static const int limits[F_COUNT] = {NAME_LEN - 1, CATEGORY_LEN - 1, 7, 10, 10, 7, 30, NAME_LEN - 1, 7};
    int i;

    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_VSYNC_HINT);
    InitWindow(WIDTH, HEIGHT, "StockSafe - Inventory and Expiry Management System");
    if (!IsWindowReady()) {
        fprintf(stderr, "Could not open a window. A desktop display with OpenGL is needed.\n");
        return;
    }
    SetTargetFPS(60);
    SetExitKey(KEY_NULL);                    /* Esc should not close the app */
    ChangeDirectory(GetApplicationDirectory());
    regular = load_font("assets/DejaVuSans.ttf");
    bold = load_font("assets/DejaVuSans-Bold.ttf");
    for (i = 0; i < F_COUNT; i++) fields[i].max = limits[i];

    today = date_today();
    inv_init(&inv);
    queue_init(&alerts);
    load_data();
    inv_sort(&inv, sortKey);
    inv_build_alerts(&inv, today, &alerts);

    while (!WindowShouldClose()) frame();

    queue_clear(&alerts);
    inv_free(&inv);
    UnloadFont(regular);
    UnloadFont(bold);
    CloseWindow();
}
