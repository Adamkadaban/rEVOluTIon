/* Host tests for the computer player of Connect 4: legal moves, tactics, and levels
 * that are really harder than the one below. */
#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>
#include "../../apps/connect4/connect4.c"

static int checks, fails;
#define CHECK(x) do { checks++; if (!(x)) { fails++; printf("FAIL %d: %s\n", __LINE__, #x); } } while (0)

static u32 now_ms;
static u32 fake_ticks(void) { return now_ms; }
static void fake_delay(u32 ms) { now_ms += ms; }    /* 512 positions take a millisecond */

/* Columns from the left, one digit for each disc. The human starts. */
static void play(Rack *b, const char *moves)
{
    reset(b);
    for (int i = 0; moves[i]; i++) CHECK(drop(b, moves[i] - '0', i & 1 ? CPU : HUMAN) >= 0);
}

/* `first` begins. Returns 1 if it wins, -1 if the other level does. */
static int match(int first, int second)
{
    Rack b, turned;
    reset(&b);
    for (int turn = 0; !b.result; turn ^= 1) {
        turned = b;                     /* cpu_move always plays the CPU's discs */
        for (int c = 0; !turn && c < COLS; c++)
            for (int r = 0; r < b.height[c]; r++) turned.disc[c][r] = (u8)(HUMAN + CPU - b.disc[c][r]);
        int c = cpu_move(&turned, turn ? second : first);
        CHECK(drop(&b, c, turn ? CPU : HUMAN) >= 0);
        if (b.result == 0 && b.count > CELLS) return 0;
    }
    return b.result == HUMAN ? 1 : b.result == CPU ? -1 : 0;
}

static int wins(int strong, int weak, int games)
{
    int won = 0;
    for (int i = 0; i < games; i++) won += i & 1 ? match(strong, weak) == 1 : match(weak, strong) == -1;
    return won;
}

int main(void)
{
    static AppAPI api;
    Rack b;
    api.ticks = fake_ticks;
    api.delay_ms = fake_delay;
    clock = &api;
    rng = 12345;

    for (int level = EASY; level <= HARD; level++) {
        play(&b, "0102033"); CHECK(b.count == 7);
        play(&b, "051525"); drop(&b, 6, HUMAN);         /* 0 1 2 6 against three 5s */
        CHECK(cpu_move(&b, level) == 5);                /* all levels take a win */
        if (level == EASY) continue;
        play(&b, "00112"); CHECK(cpu_move(&b, level) == 3);     /* and these block */
        play(&b, "3030303"); CHECK(b.result == HUMAN && cpu_move(&b, level) == -1);
        for (int i = 0; i < 20; i++) { play(&b, "26364"); int c = cpu_move(&b, level); CHECK(c == 1 || c == 5); }
    }
    int missed = 0;
    for (int i = 0; i < 300; i++) { play(&b, "00112"); missed += cpu_move(&b, EASY) != 3; }
    CHECK(missed > 40 && missed < 160);

    /* Hard sees the open three before it is there. */
    play(&b, "3"); drop(&b, 0, CPU); drop(&b, 2, HUMAN);
    int c = cpu_move(&b, HARD); CHECK(c == 1 || c == 4);
    /* The last free socket. */
    reset(&b);
    for (int i = 0; i < CELLS - 1; i++) {
        int column = i % COLS, r = b.height[column]++;
        b.disc[column][r] = (u8)((column / 2 + r) & 1 ? HUMAN : CPU);
        b.count++;
    }
    for (int level = EASY; level <= HARD; level++) CHECK(cpu_move(&b, level) == 6);

    u32 start = now_ms, slowest = 0;
    int medium = wins(MEDIUM, EASY, 200), hard = wins(HARD, MEDIUM, 40);
    for (int i = 0; i < 6; i++) {
        play(&b, (const char *[]){ "3", "33", "3342", "0", "343", "3333" }[i]);
        if (b.count % 2 == 0) drop(&b, 1, HUMAN);
        start = now_ms; cpu_move(&b, HARD);
        if (now_ms - start > slowest) slowest = now_ms - start;
    }
    CHECK(medium >= 170 && hard >= 28 && slowest <= THINK_MS + 100);
    printf("connect4: %d checks, %d failed. Medium beats easy %d/200, hard beats medium %d/40, slowest %u ms\n",
           checks, fails, medium, hard, slowest);
    return fails != 0;
}
