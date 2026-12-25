#include "pulse.h"

/* This can live in static RAM on a device. No file system needed. */
static mt_model brain;

int main(void) {
    mt_match answer;
    mt_result reading;
    const uint8_t first[] = {20, 200, 40};
    const uint8_t second[] = {24, 203, 38};
    mt_init(&brain);
    if (mt_teach(&brain.language, "start timer", "timer_on")) return 1;
    if (mt_ask(&brain.language, "start timer please", &answer) || !answer.answer) return 2;
    if (mt_learn(&brain.vectors, first, 3, "idle", &reading)) return 3;
    if (mt_predict(&brain.vectors, second, 3, 1, &reading) || !reading.label) return 4;
    for (int i = 0; i < 12; ++i) mt_observe(&brain.stream, "ABC"[i%3]);
    return mt_next(&brain.stream, 0).byte == 'A' ? 0 : 5;
}
