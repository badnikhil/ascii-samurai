#include "crew.h"

#include <assert.h>
#include <pthread.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

struct Crew {
    pthread_t hand[CREW_MOST];
    int32_t hands;
    pthread_mutex_t lock; /* over all below */
    pthread_cond_t begins, ends;
    CrewWork work;
    void *about;
    int32_t parts, next, left; /* the first that nobody has taken; not yet done */
    bool goes_home;
};

static void *hand_lives(void *own);
static bool do_one(Crew *crew);

Crew *crew_start(int32_t hands) {
    assert(hands <= CREW_MOST);
    Crew *crew = hands > 0 ? calloc(1, sizeof *crew) : NULL;
    if (!crew) {
        return NULL;
    }
    pthread_mutex_init(&crew->lock, NULL);
    pthread_cond_init(&crew->begins, NULL);
    pthread_cond_init(&crew->ends, NULL);
    while (crew->hands < hands &&
           pthread_create(&crew->hand[crew->hands], NULL, hand_lives, crew) == 0) {
        crew->hands++;
    }
    if (crew->hands < hands) {
        fprintf(stderr, "crew: only %d of %d threads\n", crew->hands, hands);
    }
    return crew;
}

void crew_end(Crew *crew) {
    if (!crew) {
        return;
    }
    pthread_mutex_lock(&crew->lock);
    crew->goes_home = true;
    pthread_cond_broadcast(&crew->begins);
    pthread_mutex_unlock(&crew->lock);
    for (int32_t i = 0; i < crew->hands; i++) {
        pthread_join(crew->hand[i], NULL);
    }
    pthread_cond_destroy(&crew->begins);
    pthread_cond_destroy(&crew->ends);
    pthread_mutex_destroy(&crew->lock);
    free(crew);
}

void crew_share(Crew *crew, CrewWork work, void *about, int32_t parts) {
    if (!crew) {
        for (int32_t part = 0; part < parts; part++) {
            work(about, part);
        }
        return;
    }
    pthread_mutex_lock(&crew->lock);
    crew->work = work;
    crew->about = about;
    crew->next = 0;
    crew->parts = crew->left = parts;
    pthread_cond_broadcast(&crew->begins);
    while (do_one(crew)) {
    }
    while (crew->left > 0) {
        pthread_cond_wait(&crew->ends, &crew->lock);
    }
    pthread_mutex_unlock(&crew->lock);
}

static void *hand_lives(void *own) {
    Crew *crew = own;
    pthread_mutex_lock(&crew->lock);
    while (!crew->goes_home) {
        if (!do_one(crew)) {
            pthread_cond_wait(&crew->begins, &crew->lock);
        }
    }
    pthread_mutex_unlock(&crew->lock);
    return NULL;
}

/* Held when it is called and when it returns, not while it works. False: nothing left to take. */
static bool do_one(Crew *crew) {
    if (crew->next >= crew->parts) {
        return false;
    }
    const int32_t part = crew->next++;
    pthread_mutex_unlock(&crew->lock);
    crew->work(crew->about, part);
    pthread_mutex_lock(&crew->lock);
    if (--crew->left == 0) {
        pthread_cond_signal(&crew->ends);
    }
    return true;
}
