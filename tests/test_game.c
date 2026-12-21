#define _POSIX_C_SOURCE 200809L
#include <stdbool.h>
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <math.h>
double review_time = 0;
bool review_close = true;
int review_pressed = 0, review_down = 0;
#define main original_app_main
#include "../game3.c"
#undef main
static int checks = 0;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        assert(x);                                                                                 \
        checks++;                                                                                  \
    } while (0)
static Tile tiles[MAX_TILES];
static Player p;
static GameState state;
static Tile tile(float x, float y, TileType type) {
    return (Tile){x, y, x, 50, 50, type, true, x};
}
static void flat(void) {
    p = freshPlayer(0);
    p.x = 100;
    p.y = 450;
    p.is_jumping = false;
    state = (GameState){.level = 1};
    tiles[0] = tile(0, 500, TILE_GROUND);
    tiles[0].width = 5000;
}
static void tick(int count, int n) {
    for (int i = 0; i < n; i++)
        updatePhysics(&state, &p, tiles, count, (float)FIXED_STEP);
}
static void writeText(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    assert(f);
    assert(fputs(text, f) >= 0);
    assert(!fclose(f));
}
static float schedule(int hz) {
    flat();
    p.moveInput = 1;
    double accumulated = 0;
    int steps = 0;
    for (int frame = 0; frame < hz * 2; frame++) {
        accumulated += 1.0 / hz;
        while (accumulated + 1e-12 >= FIXED_STEP) {
            tick(1, 1);
            accumulated -= FIXED_STEP;
            steps++;
        }
    }
    CHECK(steps == 240);
    return p.x;
}
int main(void) {
    char directory[256];
    snprintf(directory, sizeof(directory), "tests/tmp-%ld", (long)getpid());
    CHECK(setenv("QUICK_JUMP_ORIGINAL_DATA", directory, 1) == 0);
    for (int i = 1; i <= 5; i++) {
        char filename[32];
        snprintf(filename, sizeof(filename), "level%d.txt", i);
        int count = 0;
        loadLevel(filename, tiles, &count);
        CHECK(count > 0);
        int flags = 0;
        for (int j = 0; j < count; j++)
            if (tiles[j].type == TILE_GOAL)
                flags++;
        CHECK(flags == 1);
        CHECK(levelWidth(tiles, count) == 2500);
    }
    puts("PASS: all five original maps load, with a visible finish added in memory.");
    float a = schedule(30), b = schedule(60), c = schedule(144);
    CHECK(fabsf(a - b) < .001f && fabsf(b - c) < .001f);
    CHECK(fabsf(a - 700) < .02f);
    flat();
    p.jump_buffer = .12f;
    tick(1, 1);
    CHECK(p.y_velocity < -700);
    CHECK(p.is_jumping);
    p.jump_buffer = .12f;
    float vy = p.y_velocity;
    tick(1, 1);
    CHECK(p.y_velocity > vy);
    flat();
    p.is_jumping = true;
    p.coyote_timer = .07f;
    p.y = 449;
    p.jump_buffer = .12f;
    tick(1, 1);
    CHECK(p.y_velocity < -700);
    flat();
    p.y = 442;
    p.y_velocity = 160;
    p.is_jumping = true;
    p.jump_buffer = .12f;
    tick(1, 12);
    CHECK(p.y_velocity < 0);
    flat();
    p.jump_buffer = .12f;
    float minimum = p.y;
    for (int i = 0; i < 120; i++) {
        tick(1, 1);
        minimum = fminf(minimum, p.y);
    }
    CHECK(minimum > 305 && minimum < 310);
    CHECK(!p.is_jumping && p.y == 450);
    review_down = KEY_A;
    handleInput(&p);
    CHECK(p.moveInput == -1);
    review_down = KEY_D;
    handleInput(&p);
    CHECK(p.moveInput == 1);
    review_pressed = KEY_SPACE;
    handleInput(&p);
    CHECK(p.jump_buffer == .12f);
    review_down = 0;
    review_pressed = 0;
    puts("PASS: frame independence, original speed/jump height, jump buffer, coyote time, no "
         "double jump, input aliases.");
    flat();
    tiles[1] = tile(100, 450, TILE_SCORE);
    tick(2, 2);
    CHECK(p.score == 50 && !tiles[1].active);
    CHECK(state.popups[0].remaining > 0);
    tick(2, 120);
    CHECK(p.score == 50 && state.popups[0].remaining == 0);
    flat();
    tiles[1] = tile(2300, 450, TILE_GOAL);
    p.x = 2301;
    p.y = 700;
    tick(2, 1);
    CHECK(state.gameOver && !state.gameWon);
    flat();
    tiles[1] = tile(2300, 450, TILE_GOAL);
    p.x = 2301;
    tick(2, 1);
    CHECK(state.gameWon);
    flat();
    tiles[1] = tile(100, 450, TILE_DEBUFF);
    tick(2, 1);
    CHECK(p.speed_mod == .4f);
    tick(2, 370);
    CHECK(p.speed_mod == 1 && p.debuff_timer == 0);
    flat();
    tiles[0] = tile(100, 300, TILE_MOVING);
    p.x = 61;
    p.y = 250;
    p.support_tile = 0;
    tick(1, 1);
    CHECK(p.x > 61 && !p.is_jumping);
    flat();
    tiles[0] = tile(100, 300, TILE_MOVING);
    tiles[1] = tile(150, 300, TILE_MOVING);
    p.x = 140;
    p.y = 250;
    p.support_tile = 0;
    tick(2, 1);
    CHECK(fabsf(p.x - (140 + sinf((float)FIXED_STEP * 2) * 100)) < .001f);
    tick(2, 720);
    CHECK(!p.is_jumping && fabsf(p.y - 250) < .01f);
    puts("PASS: pickup popups, effect expiration, real finish/death precedence, moving-platform "
         "edges/reversals/single carry.");
    flat();
    state.elapsed = 3.25;
    p.score = 100;
    int count;
    resetAttempt(1, 50, &p, &state, tiles, &count);
    CHECK(p.score == 50 && state.elapsed == 3.25 && state.deaths == 1 && count > 0);
    char name[50];
    CHECK(!loadPlayerName(name) && !strcmp(name, "guest"));
    CHECK(validPlayerName("El_2006"));
    CHECK(!validPlayerName("two words"));
    CHECK(!validPlayerName(""));
    CHECK(!validPlayerName("../bad"));
    CHECK(!validPlayerName("12345678901"));
    CHECK(savePlayerName("El"));
    CHECK(loadPlayerName(name) && !strcmp(name, "El"));
    CHECK(!savePlayerName("two words"));
    CHECK(loadPlayerName(name) && !strcmp(name, "El"));
    writeText(dataPath("profile.txt"), "two words\n");
    CHECK(!loadPlayerName(name) && !strcmp(name, "guest"));
    CHECK(savePlayerName("guest"));
    // Old account files must remain untouched, and are never read by the game.
    const char *legacy = dataPath("users.txt");
    writeText(legacy, "legacy data\n");
    CHECK(savePlayerName("El"));
    char legacyText[64] = {0};
    FILE *old = fopen(legacy, "rb");
    assert(old);
    fread(legacyText, 1, sizeof(legacyText) - 1, old);
    fclose(old);
    CHECK(!strcmp(legacyText, "legacy data\n"));
    CHECK(savePreferences(2, false, false));
    int theme = 0;
    bool music = true, effects = true;
    loadPreferences(&theme, &music, &effects);
    CHECK(theme == 2 && !music && !effects);
    writeText(dataPath("settings.txt"), "1 0\n");
    theme = 0;
    music = true;
    effects = true;
    loadPreferences(&theme, &music, &effects);
    CHECK(theme == 1 && !music && effects);
    puts("PASS: retry rollback, local name validation/persistence, legacy-data preservation, "
         "independent audio preferences and legacy settings.");
    const char *path = dataPath("test-board.txt");
    char boardPath[2048];
    snprintf(boardPath, sizeof(boardPath), "%s", path);
    CHECK(updateLeaderboard(boardPath, "El", 100, 30));
    CHECK(updateLeaderboard(boardPath, "Other", 100, 20));
    LeaderboardEntry board[5];
    CHECK(loadLeaderboardDisplay(boardPath, board) == 2);
    CHECK(!strcmp(board[0].name, "Other"));
    CHECK(updateLeaderboard(boardPath, "El", 150, 40));
    loadLeaderboardDisplay(boardPath, board);
    CHECK(!strcmp(board[0].name, "El"));
    FILE *f = fopen(boardPath, "wb");
    assert(f);
    for (int i = 0; i < 100; i++)
        fprintf(f, "u%d %d 10\n", i, 100 - i);
    fclose(f);
    CHECK(updateLeaderboard(boardPath, "NewBest", 9999, 1));
    CHECK(loadLeaderboardDisplay(boardPath, board) == 5);
    CHECK(!strcmp(board[0].name, "NewBest"));
    const char *bad = "okay 100 1\nbad row\nlater 900 1\n";
    writeText(boardPath, bad);
    CHECK(!updateLeaderboard(boardPath, "El", 99999, 1));
    char back[256] = {0};
    f = fopen(boardPath, "rb");
    assert(f);
    fread(back, 1, sizeof(back) - 1, f);
    fclose(f);
    CHECK(!strcmp(back, bad));
    remove(boardPath);
    int level = 1, totalScore = 0;
    double totalTime = 1.25;
    bool keep = true, running = true;
    state = (GameState){.level = 1, .gameWon = true, .elapsed = 3.75};
    p = freshPlayer(200);
    review_close = false;
    review_pressed = KEY_ENTER;
    runEndScreen(&level, &p, &state, &totalScore, &totalTime, "El", &keep, &running, (Sound){0}, 0);
    CHECK(level == 2 && totalScore == 200 && totalTime == 5.0);
    review_pressed = KEY_R;
    runEndScreen(&level, &p, &state, &totalScore, &totalTime, "El", &keep, &running, (Sound){0}, 0);
    CHECK(level == 2 && totalScore == 200 && totalTime == 8.75);
    review_pressed = KEY_M;
    runEndScreen(&level, &p, &state, &totalScore, &totalTime, "El", &keep, &running, (Sound){0}, 0);
    CHECK(!keep);
    review_close = true;
    review_pressed = 0;
    level = 1;
    totalScore = 0;
    totalTime = 24.5;
    keep = true;
    running = true;
    remove(dataPath("leaderboard.txt"));
    state = (GameState){.level = 1, .gameWon = false, .elapsed = 5.1};
    p = freshPlayer(200);
    runEndScreen(&level, &p, &state, &totalScore, &totalTime, "El", &keep, &running, (Sound){0}, 0);
    f = fopen(dataPath("leaderboard.txt"), "rb");
    CHECK(!f);
    state.gameWon = true;
    runEndScreen(&level, &p, &state, &totalScore, &totalTime, "El", &keep, &running, (Sound){0}, 0);
    CHECK(loadLeaderboardDisplay(dataPath("leaderboard.txt"), board) == 1);
    CHECK(board[0].score == 200 && board[0].timeTaken == 30);
    level = 2;
    totalTime += state.elapsed;
    state.elapsed = 6.2;
    p.score = 250;
    runEndScreen(&level, &p, &state, &totalScore, &totalTime, "El", &keep, &running, (Sound){0}, 0);
    CHECK(loadLeaderboardDisplay(dataPath("leaderboard.txt"), board) == 1);
    CHECK(board[0].score == 250 && board[0].timeTaken == 36);
    state.gameWon = false;
    p.score = 999;
    runEndScreen(&level, &p, &state, &totalScore, &totalTime, "El", &keep, &running, (Sound){0}, 0);
    loadLeaderboardDisplay(dataPath("leaderboard.txt"), board);
    CHECK(board[0].score == 250);
    state.gameWon = true;
    p.score = 250;
    state.elapsed = 9;
    runEndScreen(&level, &p, &state, &totalScore, &totalTime, "El", &keep, &running, (Sound){0}, 0);
    CHECK(loadLeaderboardDisplay(dataPath("leaderboard.txt"), board) == 1);
    CHECK(board[0].score == 250 && board[0].timeTaken == 36);
    puts("PASS: sorting/ties, full-board insertion, corrupt-file preservation, per-level wins "
         "saved, failed/repeated attempts do not inflate scores.");
    remove(dataPath("users.txt"));
    remove(dataPath("profile.txt"));
    remove(dataPath("settings.txt"));
    remove(dataPath("leaderboard.txt"));
    CHECK(rmdir(directory) == 0);
    printf("%d checks passed.\n", checks);
    return 0;
}
