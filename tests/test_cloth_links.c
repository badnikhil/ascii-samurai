/* Which node of a piece of cloth is linked to which, and how near and how far apart they may be. */
#include "check.h"

#include "cloth.h"

#define ROOM 200

typedef struct {
    Vec3 open[32];
    ClothLink links[ROOM];
    int32_t count;
} Net;

static Net flat_sheet(ClothPiece piece);
static int32_t find(const Net *net, int32_t a, int32_t b);
static void check_link(const Net *net, ClothLink wanted);

/* 4 nodes hanging from one: 3 links along and 2 for its stiffness */
TEST(a_strand_is_linked_along_and_over_one) {
    const Net net = flat_sheet((ClothPiece){ .cols = 1, .rows = 4, .held_rows = 1, .bend = 0.9f });
    CHECK_INT(net.count, 5);
    check_link(&net, (ClothLink){ 0, 1, 0.2f, 0.2f });
    check_link(&net, (ClothLink){ 2, 3, 0.2f, 0.2f });
    check_link(&net, (ClothLink){ 0, 2, 0.36f, INFINITY });
    check_link(&net, (ClothLink){ 1, 3, 0.36f, INFINITY });
}

/* 3 columns 0.1 m apart, 3 rows 0.2 m apart, the first row held. Free are 6 nodes; across 2 rows of
 * 2; 2 x 4 diagonals; over one across 2, along 3; along 6. */
TEST(a_sheet_is_linked_across_along_and_in_its_diagonals) {
    const Net net = flat_sheet(
        (ClothPiece){ .cols = 3, .rows = 3, .held_rows = 1, .fold = 0.5f, .bend = 0.8f });
    CHECK_INT(net.count, 4 + 8 + 2 + 3 + 6);
    CHECK_INT(find(&net, 0, 1), -1); /* both held */
    check_link(&net, (ClothLink){ 4, 5, 0.05f, 0.1f });
    check_link(&net, (ClothLink){ 1, 5, 0, 0.2236068f });
    check_link(&net, (ClothLink){ 2, 4, 0, 0.2236068f });
    check_link(&net, (ClothLink){ 6, 8, 0.08f, INFINITY });
    check_link(&net, (ClothLink){ 1, 7, 0.32f, INFINITY });
    check_link(&net, (ClothLink){ 5, 8, 0.2f, 0.2f });
    CHECK_INT(find(&net, 3, 5) < 0, 0);
    CHECK_INT(find(&net, 5, 6), -1); /* the end of one row and the start of the next */
}

/* every node of a ring has a neighbour on both sides */
TEST(a_closed_piece_goes_round) {
    const Net net = flat_sheet(
        (ClothPiece){ .cols = 5, .rows = 2, .closed = true, .held_rows = 1, .fold = 1, .bend = 1 });
    CHECK_INT(net.count, 5 + 10 + 5 + 0 + 5);
    CHECK(find(&net, 9, 5) >= 0);                          /* across */
    CHECK(find(&net, 4, 5) >= 0 && find(&net, 0, 9) >= 0); /* diagonals of the last cell */
    CHECK(find(&net, 8, 5) >= 0 && find(&net, 9, 6) >= 0); /* over one */
}

/* the nodes of a piece need not be the first of the cloth */
TEST(links_name_the_nodes_of_the_whole_cloth) {
    const Net net = flat_sheet((ClothPiece){ .first = 7, .cols = 1, .rows = 3, .held_rows = 1 });
    CHECK_INT(net.count, 3);
    check_link(&net, (ClothLink){ 7, 8, 0.2f, 0.2f });
    check_link(&net, (ClothLink){ 7, 9, 0, INFINITY });
}

/* A pass that goes down the columns last leaves the least stretch: each link finds the one above it
 * done. */
TEST(links_along_come_last_from_the_top) {
    const Net net = flat_sheet(
        (ClothPiece){ .cols = 3, .rows = 4, .held_rows = 1, .fold = 0.5f, .bend = 0.8f });
    for (int32_t i = 0; i < 9; i++) {
        CHECK_INT(net.links[net.count - 9 + i].a, i);
        CHECK_INT(net.links[net.count - 9 + i].b, i + 3);
    }
}

/* two held rows give a strand its direction; nothing links them */
TEST(held_rows_are_not_linked_to_each_other) {
    const Net net = flat_sheet((ClothPiece){ .cols = 2, .rows = 3, .held_rows = 2, .fold = 1 });
    CHECK_INT(find(&net, 0, 2), -1);
    CHECK_INT(find(&net, 0, 3), -1);
    CHECK_INT(net.count, 1 + 2 + 0 + 2 + 2);
}

/* columns 0.1 m apart to the east, rows 0.2 m below each other */
static Net flat_sheet(ClothPiece piece) {
    Net net = { .count = 0 };
    for (int32_t i = 0; i < piece.cols * piece.rows; i++) {
        const int32_t col = i % piece.cols, row = i / piece.cols;
        net.open[piece.first + i] = (Vec3){ 3 + 0.1f * (float)col, 5, 2 - 0.2f * (float)row };
    }
    net.count = cloth_links_of(&piece, net.open, net.links);
    return net;
}

/* the index of the link between two nodes, either way round; -1: there is none, -2: more than one
 */
static int32_t find(const Net *net, int32_t a, int32_t b) {
    int32_t found = -1;
    for (int32_t i = 0; i < net->count; i++) {
        const ClothLink link = net->links[i];
        if ((link.a == a && link.b == b) || (link.a == b && link.b == a)) {
            found = found == -1 ? i : -2;
        }
    }
    return found;
}

static void check_link(const Net *net, ClothLink wanted) {
    const int32_t i = find(net, wanted.a, wanted.b);
    CHECK(i >= 0);
    if (i >= 0) {
        CHECK_NEAR(net->links[i].shortest_m, wanted.shortest_m, 1e-5);
        if (isinf(wanted.longest_m)) {
            CHECK(isinf(net->links[i].longest_m));
        } else {
            CHECK_NEAR(net->links[i].longest_m, wanted.longest_m, 1e-5);
        }
    }
}
