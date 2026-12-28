#include "villager_people.h"

/* clang-format off */
const VillagerPerson VILLAGER_PEOPLE[VILLAGER_KINDS] = {
    [VILLAGER_ELDER] = { 1.52f, 48, 1, 0.21f, 1.02f, 0.94f, 1, 0.72f, 0.95f, 0.74f,
                         0.24f, 0.012f, 0.7f, 0.12f, 0, 0.3f },
    [VILLAGER_WOMAN] = { 1.47f, 45, 9, 0.21f, 0.98f, 1.0f, 1, 1.12f, 2.3f, 0.90f,
                         0.09f, 0.004f, 1, 0.75f, 0.22f, 0.6f },
    [VILLAGER_FARMER] = { 1.58f, 53, 28, 0.21f, 1.14f, 0.94f, 1, 1.05f, 2.4f, 0.82f,
                          0.05f, 0.008f, 0.8f, 0.2f, 0.30f, 0.9f },
    /* bent double, small steps, never in a hurry */
    [VILLAGER_GRANDMOTHER] = { 1.39f, 41, 1, 0.21f, 0.92f, 1.04f, 1.02f, 0.55f, 0.75f, 0.62f,
                               0.46f, 0.020f, 0.5f, 0.14f, 0, 0.2f },
    /* upright, his weight back on his heels, wide slow steps */
    [VILLAGER_BROAD] = { 1.66f, 84, 26, 0.25f, 1.27f, 1.30f, 1.34f, 0.96f, 2.0f, 1.04f,
                         -0.05f, 0.006f, 0.6f, 0.2f, 0.26f, 0.7f },
    /* light on the feet: short quick steps */
    [VILLAGER_CHILD] = { 1.13f, 20, 0, 0.17f, 0.88f, 0.90f, 0.86f, 1.15f, 2.6f, 0.92f,
                         0.03f, 0, 1, 0.5f, 0.15f, 1 },
};
/* clang-format on */
