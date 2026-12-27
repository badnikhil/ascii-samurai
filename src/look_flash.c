#include "look_flash.h"

#include "hero_mesh.h"
#include "look_blow_letters.h"
#include "look_scene.h"
#include "sim.h"

#define SHINES_S 0.35f /* its light on what stands round it */
/* the images go out one after the other, the one she left first: she is what stays */
#define FIRST_LASTS_S 0.18f
#define LAST_LASTS_S 0.36f
#define DRAGGED_M 0.45f /* while it goes out an image is drawn after her */
/* its letters: finer than those of a blow, as hers are, and from afar still to be seen */
#define IMAGE_LETTER_M 0.03f
#define IMAGE_LETTER 0.3f
#define IMAGE_COLS 80
#define IMAGE_ROWS 56
#define APART_M 0.44f /* the least from one image to the next, as the eye sees them */
#define FAR_BEHIND_M 0.18f
#define HIPS_M 0.92f
#define STREAKS 7
#define STREAK_S 0.22f
#define STREAK_PIECES 22
#define RINGS 2
#define RING_SIGNS 56
#define RING_S 0.42f
#define RING_FAR_M 1.25f
#define POWDER_FROM_M 0.02f
#define SALT 0xf1a5u

/* thin where she turns to the eye, thick at her outline */
static const char THIN_TO_THICK[] = ":-=+x*%#";
static const char RING_LOOKS[] = "=~=-";

typedef struct {
    int32_t count;
    float lasts_s, letter; /* its height against the letters of a blow */
    float aside_mps, up_mps, drag_per_s, falls_mps2;
    float from_m; /* it begins up to so high over the ground */
    float look, thick;
    const char *signs;
} Thrown;
/* sparks of the light of her eyes; and snow: it is light, the air stops it, and it hangs */
static const Thrown SPARKS = { .count = 240,
                               .lasts_s = 0.75f,
                               .letter = 1.1f,
                               .aside_mps = 2.2f,
                               .up_mps = 3.2f,
                               .drag_per_s = 0.5f,
                               .falls_mps2 = 9.8f,
                               .from_m = 1.2f,
                               .look = BLOW_IMAGE + 1,
                               .thick = 1,
                               .signs = "'*.+" };
static const Thrown POWDER = { .count = 1300,
                               .lasts_s = 1.5f,
                               .letter = 1.3f,
                               .aside_mps = 4.0f,
                               .up_mps = 12.0f,
                               .drag_per_s = 5.0f,
                               .falls_mps2 = 0.9f,
                               .from_m = 0.3f,
                               .look = BLOW_DUST,
                               .thick = 3,
                               .signs = "*.+:" };

typedef struct { /* what of her is nearest to the eye behind a letter */
    bool is_there;
    float near_m, edge; /* edge: 0 turned to the eye .. 1 seen along */
} ImageCell;

typedef struct { /* the net of letters that she is drawn in: from the origin of the picture */
    Vec3 middle, right, up, to_eye;
    float high_m; /* a letter */
    ImageCell cells[IMAGE_ROWS][IMAGE_COLS];
} ImageNet;

static void make_next_image(LookScene *look, const Sim *sim);
static void make_image(LookScene *look, const HeroFigure *her, int32_t nth, float aside_m);
static bool is_outline(const ImageNet *net, int32_t col, int32_t row);
static void add_triangle(ImageNet *net, const MeshVertex *a, const MeshVertex *b,
                         const MeshVertex *c);
static void add_images(LookScene *look, const FlashStep *flash, float age_s);
static void add_streaks(LookScene *look, const FlashStep *flash, float age_s);
static void add_ring(LookScene *look, Vec3 at, float age_s);
static void throw_up(LookScene *look, const FlashStep *flash, const Thrown *what, float age_s);
static void add_glow(LookScene *look, Vec3 at, float half_m, float light);

void look_flash_light(LookScene *look, const Sim *sim) {
    const FlashStep *flash = &sim->flash;
    const float age_s = fmaxf(flash->age_s - look->back_s, 0);
    const float left = flash->count > 0 ? fmaxf(1 - age_s / SHINES_S, 0) : 0;
    const Vec3 from = vec3_sub(flash->from, look->origin), to = vec3_sub(flash->to, look->origin);
    look->flash.from = (Vec4){ from.x, from.y, from.z, left * left };
    look->flash.to = (Vec4){ to.x, to.y, to.z, flash->count > 0 ? age_s : FLASH_FELT_S };
}

void look_flash_add(LookScene *look, const Sim *sim) {
    const FlashStep *flash = &sim->flash;
    if (!flash_is_felt(flash)) {
        return;
    }
    if (look->flash.made != flash->count) {
        look->flash.made = flash->count;
        look->flash.images_made = look->flash.letter_count = 0;
    }
    if (look->flash.images_made < flash->image_count) {
        make_next_image(look, sim);
    }
    const float age_s = look->flash.to.w;
    add_images(look, flash, age_s);
    add_streaks(look, flash, age_s);
    add_ring(look, flash->from, age_s);
    add_ring(look, flash->to, age_s);
    throw_up(look, flash, &SPARKS, age_s);
    const Vec2 at = { flash->to.x, flash->to.y };
    if (snow_depth_m(look->snow, look->terrain, at) > POWDER_FROM_M) {
        throw_up(look, flash, &POWDER, age_s);
    }
}

/* ---- she, as she was there ---- */

/* PERF: 1 ms each, so one in a picture. The farthest first: the others hide it. */
static void make_next_image(LookScene *look, const Sim *sim) {
    const FlashStep *flash = &sim->flash;
    const Vec3 way = vec3_sub(flash->to, flash->from);
    const int32_t nth = look->flash.images_made++;
    const int32_t count = flash->image_count;
    const int32_t i = vec3_dot(way, look->camera.fwd) > 0 ? count - 1 - nth : nth;
    const FlashImage *image = &flash->image[i];
    const HeroFigure her = { &image->gait, &image->outfit, &image->sword,
                             &sim->sit,    &sim->thrown,   sim->hero_has_hat };
    mesh_clear(&look->flash.body);
    hero_mesh_add(&look->flash.body, &her, look->origin, 1, NULL, NULL);
    /* seen from the front they would lie on each other: spread like cards to the side she came from */
    const float right_m = vec3_dot(way, look->camera.right);
    const float lacks_m = fmaxf(APART_M - fabsf(right_m) / (float)count, 0);
    make_image(look, &her, i, copysignf(lacks_m * (float)(count - i), -right_m));
}

/* Her surface is sorted into a net of letters that faces the eye; in each the nearest counts. */
static void make_image(LookScene *look, const HeroFigure *her, int32_t nth, float aside_m) {
    ImageNet net = { .high_m = IMAGE_LETTER_M + IMAGE_LETTER * letter_height(look),
                     .middle = vec3_sub(her->gait->body.joint[JOINT_PELVIS], look->origin) };
    net.to_eye = vec3_norm(vec3_sub(vec3_sub(look->camera.eye, look->origin), net.middle));
    net.right = vec3_norm(vec3_cross((Vec3){ 0, 0, 1 }, net.to_eye));
    net.up = vec3_cross(net.to_eye, net.right);
    const MeshVertex *vertices = look->flash.body.vertices;
    int32_t count;
    const uint32_t *index = forms_indices(true, &count);
    for (int32_t i = 0; i + 2 < count; i += 3) {
        add_triangle(&net, &vertices[index[i]], &vertices[index[i + 1]], &vertices[index[i + 2]]);
    }
    LookFlash *out = &look->flash;
    for (int32_t i = 0; i < IMAGE_ROWS * IMAGE_COLS && out->letter_count < FLASH_LETTERS; i++) {
        const int32_t row = i / IMAGE_COLS, col = i % IMAGE_COLS;
        const ImageCell *cell = &net.cells[row][col];
        if (!cell->is_there) {
            continue;
        }
        const float cols = (float)(col - IMAGE_COLS / 2) + 0.5f;
        const float x_m = cols * LETTER_BROAD * net.high_m + aside_m;
        const float y_m = ((float)(row - IMAGE_ROWS / 2) + 0.5f) * net.high_m;
        Vec3 at = vec3_add(vec3_add(look->origin, net.middle), vec3_scale(net.right, x_m));
        at = vec3_add(at, vec3_scale(net.up, y_m));
        at = vec3_add(at, vec3_scale(net.to_eye, cell->near_m));
        const float edge = is_outline(&net, col, row) ? 1 : cell->edge;
        const float sign = edge * (float)(sizeof THIN_TO_THICK - 2);
        out->image[out->letter_count] = (uint8_t)nth;
        out->letters[out->letter_count++] =
            (BlowLetter){ .pos = at,
                          .along = vec3_scale(net.right, 0.5f * LETTER_BROAD * net.high_m),
                          .over = vec3_scale(net.up, 0.5f * net.high_m),
                          .light = 1,
                          .white = BLOW_IMAGE + edge,
                          .glyph = (float)(THIN_TO_THICK[(int32_t)sign] - ' ') };
    }
}

/* nothing of her is beside it, or only what lies far behind */
static bool is_outline(const ImageNet *net, int32_t col, int32_t row) {
    static const int32_t BESIDE[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    const float here_m = net->cells[row][col].near_m;
    for (int32_t i = 0; i < 4; i++) {
        const int32_t c = col + BESIDE[i][0], r = row + BESIDE[i][1];
        const bool is_in = c >= 0 && c < IMAGE_COLS && r >= 0 && r < IMAGE_ROWS;
        if (!is_in || !net->cells[r][c].is_there ||
            net->cells[r][c].near_m < here_m - FAR_BEHIND_M) {
            return true;
        }
    }
    return false;
}

/* at places no farther apart than a letter is broad */
static void add_triangle(ImageNet *net, const MeshVertex *a, const MeshVertex *b,
                         const MeshVertex *c) {
    const Vec3 ab = vec3_sub(b->pos, a->pos), ac = vec3_sub(c->pos, a->pos);
    const float long_m = fmaxf(vec3_len(ab), vec3_len(ac)), broad_m = LETTER_BROAD * net->high_m;
    const int32_t parts = 1 + (int32_t)fminf(long_m / broad_m, 40);
    const float edge = 1 - fabsf(vec3_dot(a->normal, net->to_eye));
    for (int32_t i = 0; i <= parts; i++) {
        for (int32_t k = 0; k <= parts - i; k++) {
            const Vec3 on = vec3_add(vec3_scale(ab, (float)i / (float)parts),
                                     vec3_scale(ac, (float)k / (float)parts));
            const Vec3 off = vec3_sub(vec3_add(a->pos, on), net->middle);
            const int32_t col =
                (int32_t)floorf(vec3_dot(off, net->right) / broad_m) + IMAGE_COLS / 2;
            const int32_t row =
                (int32_t)floorf(vec3_dot(off, net->up) / net->high_m) + IMAGE_ROWS / 2;
            const float near_m = vec3_dot(off, net->to_eye);
            if (col < 0 || col >= IMAGE_COLS || row < 0 || row >= IMAGE_ROWS) {
                continue;
            }
            ImageCell *cell = &net->cells[row][col];
            if (!cell->is_there || near_m > cell->near_m) {
                *cell = (ImageCell){ true, near_m, edge };
            }
        }
    }
}

static void add_images(LookScene *look, const FlashStep *flash, float age_s) {
    const Vec3 way = vec3_norm(vec3_sub(flash->to, flash->from));
    float left[FLASH_IMAGES];
    for (int32_t i = 0; i < flash->image_count; i++) {
        const float lasts_s =
            lerpf(FIRST_LASTS_S, LAST_LASTS_S, (float)i / (float)(FLASH_IMAGES - 1));
        left[i] = clampf(1 - age_s / lasts_s, 0, 1);
        left[i] *= left[i];
        add_glow(look, flash->image[i].gait.body.joint[JOINT_WAIST], 0.9f, left[i]);
    }
    for (int32_t i = 0; i < look->flash.letter_count; i++) {
        const float light = left[look->flash.image[i]], gone = 1 - light;
        const float own = hash_unit(i, 0, SALT); /* each letter goes out at its own time */
        BlowLetter letter = look->flash.letters[i];
        letter.light *= clampf(2 * light - own * gone, 0, 1);
        letter.pos = vec3_add(letter.pos, vec3_scale(way, DRAGGED_M * own * gone * gone));
        if (letter.light > 0) {
            const float glyph = letter.glyph;
            letter.glyph = BLOW_BODY;
            add_letter(look, letter);
            letter.glyph = glyph;
            add_letter(look, letter);
        }
    }
}

/* ---- light along her way ---- */

/* The one at her hips is the brightest; the others lie round it, each a part of the way long. */
static void add_streaks(LookScene *look, const FlashStep *flash, float age_s) {
    const Vec3 way = vec3_sub(flash->to, flash->from);
    const Vec3 aside = vec3_norm((Vec3){ -way.y, way.x, 0 });
    const float gone = age_s / STREAK_S;
    for (int32_t i = 0; i < STREAKS && gone < 1; i++) {
        const bool is_first = i == 0;
        const float begins = is_first ? 0 : 0.4f * hash_unit(i, 1, SALT);
        const float ends = is_first ? 1 : 1 - 0.25f * hash_unit(i, 2, SALT);
        const float up_m = is_first ? HIPS_M : 0.25f + 1.25f * hash_unit(i, 3, SALT);
        const float off_m = is_first ? 0 : 0.5f * (hash_unit(i, 4, SALT) - 0.5f);
        const float half_m = (is_first ? 0.150f : 0.054f) * (1 - 0.7f * gone);
        for (int32_t k = 0; k < STREAK_PIECES; k++) {
            const float share = lerpf(begins, ends, ((float)k + 0.5f) / STREAK_PIECES);
            const float left = clampf(1.6f * (1 - gone) - 0.6f * (1 - share), 0, 1);
            Vec3 at = vec3_add(vec3_lerp(flash->from, flash->to, share), vec3_scale(aside, off_m));
            at.z += up_m;
            const Vec3 along = vec3_scale(way, 0.9f * (ends - begins) / STREAK_PIECES);
            const Vec3 over = vec3_norm(vec3_cross(vec3_sub(look->camera.eye, at), along));
            const float thick_m = half_m * (0.2f + 0.8f * share); /* thin where she left */
            add_letter(look, (BlowLetter){ .pos = at,
                                           .along = along,
                                           .over = vec3_scale(over, thick_m),
                                           .light = left,
                                           .white = is_first ? 1 : 0.6f,
                                           .glyph = '-' - ' ' });
            if (is_first && k % 2 == 0) {
                add_glow(look, at, 0.45f, left);
            }
        }
    }
}

static void add_ring(LookScene *look, Vec3 at, float age_s) {
    for (int32_t i = 0; i < RINGS; i++) {
        const float part = age_s / RING_S - 0.18f * (float)i;
        if (part < 0 || part >= 1) {
            continue;
        }
        const float far_m = RING_FAR_M * (1 - 0.35f * (float)i) * (0.12f + 0.88f * sqrtf(part));
        const float half_m = 0.035f + 0.06f * (1 - part);
        for (int32_t k = 0; k < RING_SIGNS; k++) {
            const float turn = TAU_F * (float)k / RING_SIGNS;
            const Vec3 out = { cosf(turn), sinf(turn), 0 };
            Vec3 pos = vec3_add(at, vec3_scale(out, far_m));
            pos.z = terrain_height(look->terrain, pos.x, pos.y) + 0.15f +
                    snow_depth_m(look->snow, look->terrain, (Vec2){ pos.x, pos.y });
            pos.z = fmaxf(pos.z, at.z + 0.02f); /* a floor or a step she stands on */
            const float along_m = 0.6f * TAU_F * far_m / RING_SIGNS;
            add_letter(look, (BlowLetter){ .pos = pos,
                                           .along = { -out.y * along_m, out.x * along_m, 0 },
                                           .over = vec3_scale(out, half_m),
                                           .light = (1 - part) * (1 - part),
                                           .white = 1 - part,
                                           .glyph = sign_of(RING_LOOKS, hash2_u32(k, i, SALT)) });
        }
    }
}

/* Small letters that fly up all along her way: they go after her, rise, and fall. */
static void throw_up(LookScene *look, const FlashStep *flash, const Thrown *what, float age_s) {
    const Vec3 way = vec3_norm(vec3_sub(flash->to, flash->from));
    const uint32_t seed = flash->count;
    const float high_m = what->letter * letter_height(look);
    const float gone_s = (1 - expf(-what->drag_per_s * age_s)) / what->drag_per_s;
    for (int32_t i = 0; i < what->count; i++) {
        const float left = 1 - age_s / (what->lasts_s * (0.35f + 0.65f * hash_unit(i, 5, seed)));
        if (left <= 0) {
            continue;
        }
        const float turn = TAU_F * hash_unit(i, 7, SALT);
        const float mps = what->aside_mps * (0.2f + 0.8f * hash_unit(i, 8, seed));
        const Vec3 goes = { mps * cosf(turn) + 1.6f * way.x, mps * sinf(turn) + 1.6f * way.y,
                            what->up_mps * (0.2f + 0.8f * hash_unit(i, 9, seed)) };
        const Vec3 from = vec3_lerp(flash->from, flash->to, hash_unit(i, 6, seed));
        Vec3 at = vec3_add(from, vec3_scale(goes, gone_s));
        at.z += what->from_m * hash_unit(i, 10, seed) - 0.5f * what->falls_mps2 * age_s * age_s;
        add_letter(look, (BlowLetter){ .pos = at,
                                       .along = vec3_scale(look->camera.right,
                                                           0.5f * LETTER_BROAD * high_m),
                                       .over = vec3_scale(look->camera.up, 0.5f * high_m),
                                       .light = fminf(what->thick * left, 1),
                                       .white = what->look,
                                       .glyph = sign_of(what->signs, hash2_u32(i, 11, SALT)) });
    }
}

static void add_glow(LookScene *look, Vec3 at, float half_m, float light) {
    add_letter(look, (BlowLetter){ .pos = at,
                                   .along = vec3_scale(look->camera.right, half_m),
                                   .over = vec3_scale(look->camera.up, half_m),
                                   .light = light,
                                   .glyph = BLOW_HALO });
}
