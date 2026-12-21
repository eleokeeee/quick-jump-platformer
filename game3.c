#define _POSIX_C_SOURCE 200809L
// ============================================================================
// QUICK JUMP - 2D Platformer
// Developed by: Eleona Kee
// Description: A C-based platformer using the Raylib library. Features include
// AABB collision, file-loaded levels, local player profiles and a leaderboard.
// For compiling: clang game3.c -o game3 $(pkg-config --cflags --libs raylib) -lm
// Pick a player name and start. No account or credentials are required.
// ============================================================================

#include "raylib.h"
#include <stdio.h>
#include <stdbool.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#else
#include <unistd.h>
#endif

// --- DEFINITIONS & CONSTANTS ---
#define SCREEN_WIDTH 800
#define SCREEN_HEIGHT 600
#define MAX_TILES 1000  // Maximum number of tiles allowed per level
#define TILE_SIZE 50    // Pixel size of each grid tile
#define GRAVITY 1800.0f // Pixels per second squared; original 60 FPS jump tuning
#define MAX_LEVELS 5    // Total number of levels in the game
#define MAX_NAME_LEN 10 // Maximum characters for a local player name

#define WIN_X 2300.0f            // The X coordinate the player must reach to win
#define FIXED_STEP (1.0 / 120.0) // Simulation tick; rendering remains independent
#define MAX_POPUPS 8
#define MAX_SAVED_SCORES 100 // Maximum number of scores kept in the leaderboard file

// --- DATA STRUCTURE DESIGN ---

// Player structure containing physical attributes, state flags, and timers for buffs/debuffs
typedef struct {
    float x, y;
    float x_velocity;
    float y_velocity;
    bool is_jumping;
    int width, height;
    int score;
    float speed_mod;
    double debuff_timer;
    float jump_mod;
    double buff_timer;
    double confuse_timer;
    float coyote_timer; // Brief grace period after leaving an edge
    float jump_buffer;  // Remembers a slightly early jump press
    int support_tile;   // Exactly one supporting moving platform
    float moveInput;    // Unmodified input direction; effects are applied in the tick
} Player;

// Enumeration of all possible tile objects that can be parsed from a level file
typedef enum {
    TILE_GROUND,
    TILE_BRICK,
    TILE_PIPE,
    TILE_SCORE,
    TILE_GOAL,
    TILE_DEBUFF,
    TILE_BUFF,
    TILE_MOVING,
    TILE_CONFUSE
} TileType;

// Tile structure representing a single physical block or item in the level
typedef struct {
    float x, y;
    float startX; // Used for moving platforms to track original position
    int width, height;
    TileType type;
    bool active;     // True if the tile is interactable/visible, false if collected
    float previousX; // Used only to interpolate drawing between simulation ticks
} Tile;

// Structure to hold a single player's record for the leaderboard
typedef struct {
    char name[50];
    int score;
    int timeTaken;
} LeaderboardEntry;

typedef struct {
    float x, y, remaining;
} PointPopup;

// Structure managing the current progression and win/loss state of the level loop
typedef struct {
    int level;
    int timeUsed;
    bool gameOver;
    bool gameWon;
    double elapsed;     // Active time, including failed attempts; pause is excluded
    double physicsTime; // Per-attempt moving-platform/effect clock
    bool returnToMenu;
    bool restartRequested;
    int deaths;
    PointPopup popups[MAX_POPUPS];
    int nextPopup;
} GameState;

// --- FUNCTION PROTOTYPES ---
// Game Logic Prototypes
void handleInput(Player *player);
void updatePhysics(GameState *gameState, Player *player, Tile tiles[], int tileCount, float dt);
void loadLevel(const char *filename, Tile tiles[], int *tileCount);
bool updateLeaderboard(const char *filename, const char *playerName, int newScore, int timeTaken);
int loadLeaderboardDisplay(const char *filename, LeaderboardEntry board[]);

// State Machine/Screen Routines: passing currentTheme and musicOn from main
void runMainMenu(char *current_player, int *letterCount, bool *inMenu, bool *running, Sound bgm,
                 int *currentTheme, bool *musicOn, bool *effectsOn);
void runGameLevel(int currentLevel, Player *player, GameState *gameState, Tile tiles[],
                  int *tileCount, char *current_player, Sound bgm, Sound pickupSound,
                  bool effectsOn, int currentTheme);
void runEndScreen(int *currentLevel, Player *player, GameState *gameState, int *totalScore,
                  double *totalTime, char *current_player, bool *keepPlaying, bool *running,
                  Sound bgm, int currentTheme);

// Small support helpers; the original menu, renderer and function layout stay below.
// Flush rounded panel geometry before text so labels retain their draw order.
static void drawTextLabel(const char *text, int x, int y, int size, Color color) {
    BeginScissorMode(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT);
    DrawText(text, x, y, size, color);
    EndScissorMode();
}
static Player freshPlayer(int score) {
    return (Player){.x = 100,
                    .y = 100,
                    .is_jumping = true,
                    .width = 40,
                    .height = 50,
                    .score = score,
                    .speed_mod = 1,
                    .jump_mod = 1,
                    .support_tile = -1};
}
static bool solidTile(TileType type) {
    return type == TILE_GROUND || type == TILE_BRICK || type == TILE_PIPE || type == TILE_MOVING;
}
static void drawCenteredText(const char *text, int centerX, int y, int fontSize, Color color) {
    drawTextLabel(text, centerX - MeasureText(text, fontSize) / 2, y, fontSize, color);
}
static bool overlaps(Player *p, Tile *t) {
    return p->x < t->x + t->width && p->x + p->width > t->x && p->y < t->y + t->height &&
           p->y + p->height > t->y;
}
static float levelWidth(Tile tiles[], int count) {
    float width = SCREEN_WIDTH;
    for (int i = 0; i < count; i++)
        width = fmaxf(width, tiles[i].startX + tiles[i].width);
    return width;
}
static void serviceMusic(Sound music) {
    if (IsAudioDeviceReady() && IsSoundValid(music) && !IsSoundPlaying(music))
        PlaySound(music);
}
static bool validPlayerName(const char *text) {
    size_t n = strlen(text);
    if (!n || n > MAX_NAME_LEN)
        return false;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)text[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
              c == '_' || c == '-'))
            return false;
    }
    return true;
}
static bool makeFolders(char *path) {
    for (char *p = path + 1;; p++) {
        char saved = *p;
        if (!saved || saved == '/' || saved == '\\') {
            *p = '\0';
#ifdef _WIN32
            bool okay = _mkdir(path) == 0 || errno == EEXIST;
#else
            bool okay = mkdir(path, 0700) == 0 || errno == EEXIST;
#endif
            *p = saved;
            if (!okay)
                return false;
        }
        if (!saved)
            return true;
    }
}
static const char *dataPath(const char *filename) {
    static char paths[4][2048];
    static unsigned next = 0;
    char base[1800];
    const char *override = getenv("QUICK_JUMP_ORIGINAL_DATA");
    int length;
    if (override && *override)
        length = snprintf(base, sizeof(base), "%s", override);
    else {
#ifdef __APPLE__
        const char *home = getenv("HOME");
        if (!home)
            return "";
        length =
            snprintf(base, sizeof(base), "%s/Library/Application Support/QuickJumpOriginal", home);
#elif defined(_WIN32)
        const char *home = getenv("LOCALAPPDATA");
        if (!home)
            return "";
        length = snprintf(base, sizeof(base), "%s/QuickJumpOriginal", home);
#else
        const char *home = getenv("HOME");
        if (!home)
            return "";
        length = snprintf(base, sizeof(base), "%s/.local/share/quick-jump-original", home);
#endif
    }
    if (length < 0 || (size_t)length >= sizeof(base) || !makeFolders(base))
        return "";
    char *path = paths[next++ % 4];
    length = snprintf(path, 2048, "%s/%s", base, filename);
    return length >= 0 && length < 2048 ? path : "";
}
static FILE *temporaryFile(const char *filename, char *temporary, size_t size) {
    int n = snprintf(temporary, size, "%s.tmp", filename);
    if (n < 0 || (size_t)n >= size || !*filename)
        return NULL;
    return fopen(temporary, "wb");
}
static bool commitFile(FILE *file, const char *temporary, const char *filename, bool okay) {
    if (fflush(file) != 0 || ferror(file))
        okay = false;
#ifdef _WIN32
    if (_commit(_fileno(file)) != 0)
        okay = false;
#else
    if (fsync(fileno(file)) != 0)
        okay = false;
#endif
    if (fclose(file) != 0)
        okay = false;
    if (okay)
        okay = rename(temporary, filename) == 0;
    if (!okay)
        remove(temporary);
    return okay;
}
static bool loadPlayerName(char name[50]) {
    snprintf(name, 50, "guest");
    FILE *file = fopen(dataPath("profile.txt"), "rb");
    if (!file)
        return false;
    char line[64], loaded[50], extra;
    bool okay = fgets(line, sizeof(line), file) && sscanf(line, "%49s %c", loaded, &extra) == 1 &&
                validPlayerName(loaded);
    if (ferror(file))
        okay = false;
    fclose(file);
    if (okay)
        snprintf(name, 50, "%s", loaded);
    return okay;
}
static bool savePlayerName(const char *name) {
    if (!validPlayerName(name))
        return false;
    const char *path = dataPath("profile.txt");
    char temporary[2048];
    FILE *file = temporaryFile(path, temporary, sizeof(temporary));
    if (!file)
        return false;
    bool okay = fprintf(file, "%s\n", name) > 0;
    return commitFile(file, temporary, path, okay);
}
static void drawButtonLabel(Rectangle button, const char *label, int size, Color color) {
    drawCenteredText(label, (int)(button.x + button.width / 2),
                     (int)(button.y + (button.height - size) / 2), size, color);
}
static void drawPlayerLabel(const char *name, int x, int y, int maxWidth, Color color) {
    int size = 20;
    while (size > 11 && MeasureText(name, size) > maxWidth)
        size--;
    drawTextLabel(name, x, y, size, color);
}
static Sound createPickupSound(void) {
    const unsigned frames = 2646; // The first polished version's short rising chime.
    float *samples = malloc(sizeof(float) * frames);
    Sound sound = {0};
    if (!samples)
        return sound;
    float phase = 0;
    for (unsigned i = 0; i < frames; i++) {
        float t = (float)i / frames;
        phase += 2 * PI * (700 + 700 * t) / 22050;
        float envelope = fminf(t * 35, 1) * (1 - t) * (1 - t);
        samples[i] = (sinf(phase) + .2f * sinf(phase * 2)) * envelope * .3f;
    }
    Wave wave = {frames, 22050, 32, 1, samples};
    sound = LoadSoundFromWave(wave);
    free(samples);
    return sound;
}
static Sound createBackgroundMusic(void) {
    const int notes[] = {0, 7, 12, 7,  4, 7, 11, 7,  2, 9, 14, 9,  5, 9, 12, 9,
                         0, 7, 12, 16, 4, 7, 11, 14, 2, 9, 14, 17, 5, 9, 12, 7};
    const unsigned frames = 22050 * 8;
    float *samples = calloc(frames, sizeof(float));
    Sound sound = {0};
    if (!samples)
        return sound;
    for (unsigned i = 0; i < frames; i++) {
        float time = (float)i / 22050, beat = fmodf(time, .25f);
        float envelope = expf(-beat * 15) * fminf(beat * 150, 1);
        float hz = 220 * powf(2, (float)notes[(int)(time * 4) % 32] / 12);
        float bass = 110 * powf(2, (float)(notes[((int)time * 4) % 32] % 12) / 12);
        float pulse = sinf(PI * time);
        samples[i] = .13f * sinf(2 * PI * hz * time) * envelope +
                     .035f * sinf(2 * PI * bass * time) * pulse * pulse;
    }
    Wave wave = {frames, 22050, 32, 1, samples};
    sound = LoadSoundFromWave(wave);
    free(samples);
    return sound;
}

static void loadPreferences(int *theme, bool *music, bool *effects) {
    FILE *file = fopen(dataPath("settings.txt"), "rb");
    if (!file)
        return;
    char line[64], extra;
    int a, b, c;
    bool okay = false;
    if (fgets(line, sizeof(line), file)) {
        if (sscanf(line, "%1d %1d %1d %c", &a, &b, &c, &extra) == 3 && a >= 0 && a <= 2 && b >= 0 &&
            b <= 1 && c >= 0 && c <= 1) {
            *theme = a;
            *music = b != 0;
            *effects = c != 0;
            okay = true;
        }
        if (!okay && sscanf(line, "%1d %1d %c", &a, &b, &extra) == 2 && a >= 0 && a <= 2 &&
            b >= 0 && b <= 1) {
            *theme = a;
            *music = b != 0;
        }
    }
    fclose(file);
}
static bool savePreferences(int theme, bool music, bool effects) {
    const char *path = dataPath("settings.txt");
    char temporary[2048];
    FILE *file = temporaryFile(path, temporary, sizeof(temporary));
    if (!file)
        return false;
    bool okay = fprintf(file, "%d %d %d\n", theme, music, effects) > 0;
    return commitFile(file, temporary, path, okay);
}
static void showProblem(Sound music, const char *message) {
    while (!WindowShouldClose()) {
        serviceMusic(music);
        BeginDrawing();
        ClearBackground(DARKBLUE);
        drawTextLabel("QUICK JUMP", SCREEN_WIDTH / 2 - MeasureText("QUICK JUMP", 40) / 2, 180, 40,
                      GOLD);
        drawTextLabel(message, SCREEN_WIDTH / 2 - MeasureText(message, 17) / 2, 275, 17, WHITE);
        drawTextLabel("ENTER / ESC: return to menu", 230, 340, 20, WHITE);
        EndDrawing();
        if (IsKeyPressed(KEY_ENTER) || IsKeyPressed(KEY_ESCAPE))
            break;
    }
}
static void resetAttempt(int level, int baseScore, Player *player, GameState *state, Tile tiles[],
                         int *count) {
    double elapsed = state->elapsed;
    int deaths = state->deaths + 1;
    *player = freshPlayer(baseScore);
    *state = (GameState){.level = level, .elapsed = elapsed, .deaths = deaths};
    char filename[32];
    snprintf(filename, sizeof(filename), "level%d.txt", level);
    loadLevel(filename, tiles, count);
    if (!*count)
        state->returnToMenu = true;
}
static bool betterScore(LeaderboardEntry a, LeaderboardEntry b) {
    return a.score > b.score || (a.score == b.score && a.timeTaken < b.timeTaken);
}
static bool readBoard(const char *filename, LeaderboardEntry board[], int *count) {
    *count = 0;
    errno = 0;
    FILE *file = fopen(filename, "rb");
    if (!file)
        return errno == ENOENT;
    char line[256];
    bool okay = true;
    while (fgets(line, sizeof(line), file)) {
        if (!strchr(line, '\n') && !feof(file)) {
            okay = false;
            break;
        }
        char name[50], scoreText[32], timeText[32], extra;
        if (sscanf(line, "%49s %31s %31s %c", name, scoreText, timeText, &extra) != 3 ||
            !validPlayerName(name) || *count >= MAX_SAVED_SCORES) {
            okay = false;
            break;
        }
        char *end;
        errno = 0;
        long score = strtol(scoreText, &end, 10);
        if (errno || end == scoreText || *end || score < 0 || score > INT_MAX) {
            okay = false;
            break;
        }
        errno = 0;
        long time = strtol(timeText, &end, 10);
        if (errno || end == timeText || *end || time < 0 || time > INT_MAX) {
            okay = false;
            break;
        }
        for (int i = 0; i < *count; i++)
            if (!strcmp(board[i].name, name))
                okay = false;
        if (!okay)
            break;
        LeaderboardEntry *entry = &board[(*count)++];
        snprintf(entry->name, sizeof(entry->name), "%s", name);
        entry->score = (int)score;
        entry->timeTaken = (int)time;
    }
    if (ferror(file))
        okay = false;
    fclose(file);
    return okay;
}

// --- MAIN EXECUTABLE ---
int main(void) {
    // 1. Initialize Raylib window and audio context
    // Assets stay beside this original-style executable, regardless of launch folder.
    ChangeDirectory(GetApplicationDirectory());
    InitWindow(SCREEN_WIDTH, SCREEN_HEIGHT, "Quick Jump - made by Eleona Kee");
    if (!IsWindowReady())
        return 1;
    SetExitKey(KEY_NULL);

    InitAudioDevice();
    Sound bgm = {0}, pickupSound = {0};
    if (IsAudioDeviceReady()) {
        bgm = createBackgroundMusic();
        pickupSound = createPickupSound();
        SetMasterVolume(1.0f);
        if (IsSoundValid(pickupSound))
            SetSoundVolume(pickupSound, .5f);
    }

    SetTargetFPS(120);

    // Menu preferences and current local player
    bool running = true;  // Master application loop flag
    int currentTheme = 0; // Controls visual color palette
    bool musicOn = true;
    bool effectsOn = true; // Controls audio playback state
    char current_player[50] = "\0";
    int letterCount = 0;
    loadPreferences(&currentTheme, &musicOn, &effectsOn);
    loadPlayerName(current_player);
    letterCount = (int)strlen(current_player);
    if (IsSoundValid(bgm))
        SetSoundVolume(bgm, musicOn ? .25f : 0.0f);

    // --- MASTER APPLICATION LOOP ---
    while (running && !WindowShouldClose()) {

        bool inMenu = true;
        // Pass theme and music by reference so the menu settings can change their actual values
        runMainMenu(current_player, &letterCount, &inMenu, &running, bgm, &currentTheme, &musicOn,
                    &effectsOn);
        if (!running || WindowShouldClose())
            break; // Exit if user clicked 'Exit' or closed window

        // --- LEVEL PROGRESSION LOOP ---
        bool keepPlaying = true;
        int currentLevel = 1;
        int totalScore = 0;
        double totalTime = 0;

        while (keepPlaying && running && !WindowShouldClose()) {

            // Initialize fresh state and player data for the new level
            GameState gameState = {.level = currentLevel};
            Player player = freshPlayer(totalScore);
            Tile tiles[MAX_TILES];
            int tileCount = 0;

            // Execute the active gameplay loop. Pass theme by value.
            runGameLevel(currentLevel, &player, &gameState, tiles, &tileCount, current_player, bgm,
                         pickupSound, effectsOn, currentTheme);

            if (WindowShouldClose()) {
                running = false;
                break;
            }
            if (tileCount == 0 || gameState.returnToMenu) {
                keepPlaying = false;
                break;
            } // Failsafe if level file is missing

            // Execute the post-level screen (Win/Loss/Next/Retry/Menu). Pass theme by value.
            runEndScreen(&currentLevel, &player, &gameState, &totalScore, &totalTime,
                         current_player, &keepPlaying, &running, bgm, currentTheme);
        }
    }

    // --- SAFE MEMORY CLEANUP ---
    if (IsSoundValid(bgm))
        UnloadSound(bgm);
    if (IsSoundValid(pickupSound))
        UnloadSound(pickupSound);
    if (IsAudioDeviceReady())
        CloseAudioDevice();
    CloseWindow();
    return 0;
}

// --- STATE MANAGEMENT IMPLEMENTATIONS ---

// Handles UI rendering, input, and state transitions for the hub menu system
void runMainMenu(char *current_player, int *letterCount, bool *inMenu, bool *running, Sound bgm,
                 int *currentTheme, bool *musicOn, bool *effectsOn) {
    // Pre-load leaderboard data for the board screen
    LeaderboardEntry topScores[5];
    int scoresCount = loadLeaderboardDisplay(dataPath("leaderboard.txt"), topScores);

    // menuState tracks which specific sub-screen is active
    // 0 = Main hub, 1 = Rules, 2 = Leaderboard, 3 = Player name, 4 = Settings
    int menuState = 0;
    bool preferencesSaved = true;
    bool nameSelected = true;
    bool nameError = false;

    // --- LOAD YOUR CUSTOM PNG ICONS ---
    Texture2D debuffTex = LoadTexture("debuff.png");
    Texture2D scoreTex = LoadTexture("score.png");
    Texture2D buffTex = LoadTexture("buff.png");
    Texture2D pipeTex = LoadTexture("pipe.png");
    Texture2D confuseTex = LoadTexture("confuse.png");

    SetTextureFilter(debuffTex, TEXTURE_FILTER_POINT);
    SetTextureFilter(scoreTex, TEXTURE_FILTER_POINT);
    SetTextureFilter(buffTex, TEXTURE_FILTER_POINT);
    SetTextureFilter(pipeTex, TEXTURE_FILTER_POINT);
    SetTextureFilter(confuseTex, TEXTURE_FILTER_POINT);

    // Bounding boxes for buttons and UI elements
    Rectangle btnPlay = {SCREEN_WIDTH / 2.0f - 100.0f, 197.5f, 200.0f, 45.0f};
    Rectangle btnRules = {SCREEN_WIDTH / 2.0f - 100.0f, 257.5f, 200.0f, 45.0f};
    Rectangle btnBoard = {SCREEN_WIDTH / 2.0f - 100.0f, 317.5f, 200.0f, 45.0f};
    Rectangle btnSettings = {SCREEN_WIDTH / 2.0f - 100.0f, 377.5f, 200.0f, 45.0f};
    Rectangle btnExit = {SCREEN_WIDTH / 2.0f - 100.0f, 437.5f, 200.0f, 45.0f};

    Rectangle btnBack = {SCREEN_WIDTH / 2.0f - 100.0f, 470.0f, 200.0f, 45.0f};

    Rectangle boxName = {260, 280, 280, 44};
    Rectangle btnStart = {300, 373, 200, 45};
    Rectangle btnToggleMusic = {300, 225, 200, 45};
    Rectangle btnToggleEffects = {300, 285, 200, 45};
    Rectangle btnToggleTheme = {300, 345, 200, 45};

    while (*inMenu && !WindowShouldClose()) {
        serviceMusic(bgm);

        Vector2 mousePoint = GetMousePosition();
        bool click = IsMouseButtonPressed(MOUSE_LEFT_BUTTON);
        double time = GetTime();

        if (IsKeyPressed(KEY_ESCAPE)) {
            if (menuState != 0)
                menuState = 0;
            else {
                *running = false;
                *inMenu = false;
            }
        }
        bool openedProfile = false;
        if (menuState == 0 && IsKeyPressed(KEY_ENTER)) {
            menuState = 3;
            nameError = false;
            nameSelected = true;
            openedProfile = true;
        }
        if (menuState == 3) {
            if (click && CheckCollisionPointRec(mousePoint, boxName))
                nameSelected = true;
            bool shortcut = IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL) ||
                            IsKeyDown(KEY_LEFT_SUPER) || IsKeyDown(KEY_RIGHT_SUPER);
            if (shortcut && IsKeyPressed(KEY_A))
                nameSelected = true;
            if (IsKeyPressed(KEY_LEFT) || IsKeyPressed(KEY_RIGHT))
                nameSelected = false;
            int key;
            while ((key = GetCharPressed()) > 0) {
                bool allowed = (key >= 'a' && key <= 'z') || (key >= 'A' && key <= 'Z') ||
                               (key >= '0' && key <= '9') || key == '_' || key == '-';
                if (shortcut || !allowed)
                    continue;
                if (nameSelected) {
                    current_player[0] = '\0';
                    *letterCount = 0;
                    nameSelected = false;
                }
                if (*letterCount < MAX_NAME_LEN) {
                    current_player[(*letterCount)++] = (char)key;
                    current_player[*letterCount] = '\0';
                    nameError = false;
                }
            }
            if (IsKeyPressed(KEY_BACKSPACE)) {
                if (nameSelected) {
                    current_player[0] = '\0';
                    *letterCount = 0;
                    nameSelected = false;
                } else if (*letterCount > 0)
                    current_player[--(*letterCount)] = '\0';
                nameError = false;
            }
        }

        BeginDrawing();

        // --- RENDER DYNAMIC MENU BACKGROUND ---
        Color topColor, bottomColor;
        if (*currentTheme == 0) {
            topColor = ORANGE;
            bottomColor = PINK;
        } else if (*currentTheme == 1) {
            topColor = DARKBLUE;
            bottomColor = BLACK;
        } else {
            topColor = DARKGREEN;
            bottomColor = LIME;
        }

        DrawRectangleGradientV(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, topColor, bottomColor);

        // Draw scrolling parallax clouds
        float cloud1X = SCREEN_WIDTH - fmod((time * 20.0), SCREEN_WIDTH + 400);
        float cloud2X = SCREEN_WIDTH - fmod((time * 15.0) + 300.0, SCREEN_WIDTH + 400);

        DrawRectangle(cloud1X, 80, 120, 40, Fade(WHITE, 0.4f));
        DrawRectangle(cloud1X + 20, 60, 80, 40, Fade(WHITE, 0.4f));
        DrawRectangle(cloud2X, 150, 100, 30, Fade(WHITE, 0.2f));
        DrawRectangle(cloud2X + 10, 130, 60, 30, Fade(WHITE, 0.2f));

        // Draw scrolling ground
        float floorY = SCREEN_HEIGHT - TILE_SIZE;
        float floorScrollSpeed = 300.0f;
        float floorOffset = fmod(time * floorScrollSpeed, TILE_SIZE);
        for (int i = 0; i <= (SCREEN_WIDTH / TILE_SIZE) + 1; i++) {
            int rectX = (i * TILE_SIZE) - (int)floorOffset;
            DrawRectangle(rectX, floorY, TILE_SIZE, TILE_SIZE, BROWN);
            DrawRectangleLines(rectX, floorY, TILE_SIZE, TILE_SIZE, DARKBROWN);
        }

        // Draw a scenic scrolling obstacle in the menu background
        float loopTime = fmod(time, 3.0);
        float obstacleX = SCREEN_WIDTH - 50.0f - (loopTime * floorScrollSpeed);
        float debuffY = floorY - 40.0f;

        if (debuffTex.id != 0) {
            DrawTexturePro(debuffTex,
                           (Rectangle){0, 0, (float)debuffTex.width, (float)debuffTex.height},
                           (Rectangle){obstacleX, debuffY, 40, 40}, (Vector2){0, 0}, 0.0f, WHITE);
        }

        // Draw decorative animated character on menu
        float charX = 100.0f;
        float charY = floorY - 50.0f;

        if (loopTime > 1.6f && loopTime < 2.6f) {
            float jumpProgress = (loopTime - 1.6f);
            charY -= sin(jumpProgress * PI) * 140.0f;
        }

        Color hatColor, shirtColor, pantsColor;
        if (*currentTheme == 0) { // Sunset
            hatColor = MAROON;
            shirtColor = RED;
            pantsColor = DARKBLUE;
        } else if (*currentTheme == 1) { // Midnight
            hatColor = BLUE;
            shirtColor = PURPLE;
            pantsColor = DARKGRAY;
        } else { // Forest
            hatColor = ORANGE;
            shirtColor = GREEN;
            pantsColor = DARKBROWN;
        }

        DrawRectangle(charX + 5, charY, 30, 10, hatColor);
        DrawRectangle(charX + 10, charY + 10, 20, 15, RAYWHITE);
        DrawRectangle(charX + 22, charY + 12, 5, 5, BLACK);
        DrawRectangle(charX + 5, charY + 25, 30, 15, shirtColor);
        DrawRectangle(charX + 10, charY + 40, 20, 10, pantsColor);

        // Oscillating title animation
        int titleFontSize = menuState == 0 ? 85 + (int)(sin(time * 3.0) * 6.0) : 48;
        int titleY = menuState == 0 ? 55 + (int)(cos(time * 2.0) * 8.0) : 28;
        int titleX = SCREEN_WIDTH / 2 - MeasureText("QUICK JUMP", titleFontSize) / 2;

        Color titleColor, shadowColor;
        if (*currentTheme == 0) {
            titleColor = YELLOW;
            shadowColor = MAROON;
        } else if (*currentTheme == 1) {
            titleColor = SKYBLUE;
            shadowColor = DARKBLUE;
        } else {
            titleColor = GOLD;
            shadowColor = BLACK;
        }

        drawTextLabel("QUICK JUMP", titleX + 6, titleY + 6, titleFontSize, Fade(shadowColor, 0.7f));
        drawTextLabel("QUICK JUMP", titleX, titleY, titleFontSize, titleColor);

        // --- MENU SUB-STATE ROUTING ---

        // State 0: Main Hub Selection
        if (menuState == 0) {
            Rectangle buttons[5] = {btnPlay, btnRules, btnBoard, btnSettings, btnExit};
            const char *labels[5] = {"PLAY", "HOW TO PLAY", "LEADERBOARD", "SETTINGS", "EXIT GAME"};

            for (int i = 0; i < 5; i++) {
                bool hover = CheckCollisionPointRec(mousePoint, buttons[i]);

                Color baseColor, hoverColor;
                if (i == 0) {
                    baseColor = GREEN;
                    hoverColor = LIME;
                } else if (i == 4) {
                    baseColor = MAROON;
                    hoverColor = RED;
                } else {
                    baseColor = RAYWHITE;
                    hoverColor = LIGHTGRAY;
                }

                DrawRectangleRounded(buttons[i], 0.3f, 0,
                                     hover ? Fade(hoverColor, 0.85f) : Fade(baseColor, 0.85f));
                if (hover)
                    DrawRectangleRoundedLinesEx(buttons[i], 0.3f, 0, 4.0f, GOLD);

                Color textColor = (i == 4 && !hover) ? WHITE : BLACK;
                drawButtonLabel(buttons[i], labels[i], 20, textColor);

                // Route user to the selected sub-screen
                if (click && hover) {
                    if (i == 0) {
                        menuState = 3;
                        nameError = false;
                        nameSelected = true;
                    }
                    if (i == 1)
                        menuState = 1;
                    if (i == 2)
                        menuState = 2;
                    if (i == 3)
                        menuState = 4;
                    if (i == 4) {
                        *running = false;
                        *inMenu = false;
                    }
                }
            }
        }
        // State 1: Rules & Instructions
        else if (menuState == 1) {
            Rectangle rulesBg = {SCREEN_WIDTH / 2.0f - 300.0f, 100.0f, 600.0f, 345.0f};
            DrawRectangleRounded(rulesBg, 0.1f, 0, Fade(BLACK, 0.7f));
            DrawRectangleRoundedLinesEx(rulesBg, 0.1f, 0, 3.0f, GOLD);

            drawTextLabel("HOW TO PLAY?", SCREEN_WIDTH / 2 - MeasureText("HOW TO PLAY?", 30) / 2,
                          115, 30, GOLD);
            drawTextLabel("- ARROWS / A,D move. SPACE / W / UP jump.", SCREEN_WIDTH / 2 - 250, 160,
                          19, WHITE);
            drawTextLabel("- Reach the flag. P pauses; R restarts the level.",
                          SCREEN_WIDTH / 2 - 250, 190, 18, WHITE);

            int iconX = SCREEN_WIDTH / 2 - 250;
            int txtX = iconX + 35;

            if (scoreTex.id != 0)
                DrawTexturePro(scoreTex,
                               (Rectangle){0, 0, (float)scoreTex.width, (float)scoreTex.height},
                               (Rectangle){iconX, 230, 25, 25}, (Vector2){0, 0}, 0.0f, WHITE);
            drawTextLabel("= Coin (+50 Points)", txtX, 232, 20, GOLD);

            if (debuffTex.id != 0)
                DrawTexturePro(debuffTex,
                               (Rectangle){0, 0, (float)debuffTex.width, (float)debuffTex.height},
                               (Rectangle){iconX, 265, 25, 25}, (Vector2){0, 0}, 0.0f, WHITE);
            drawTextLabel("= Poison Trap (Slows You)", txtX, 267, 20, PURPLE);

            if (buffTex.id != 0)
                DrawTexturePro(buffTex,
                               (Rectangle){0, 0, (float)buffTex.width, (float)buffTex.height},
                               (Rectangle){iconX, 300, 25, 25}, (Vector2){0, 0}, 0.0f, WHITE);
            drawTextLabel("= Power Boost (Super Jump)", txtX, 302, 20, GREEN);

            if (confuseTex.id != 0)
                DrawTexturePro(confuseTex,
                               (Rectangle){0, 0, (float)confuseTex.width, (float)confuseTex.height},
                               (Rectangle){iconX, 335, 25, 25}, (Vector2){0, 0}, 0.0f, WHITE);
            drawTextLabel("= Confusion Trap (Reverses Controls)", txtX, 337, 20, ORANGE);

            if (pipeTex.id != 0)
                DrawTexturePro(pipeTex,
                               (Rectangle){0, 0, (float)pipeTex.width, (float)pipeTex.height},
                               (Rectangle){iconX, 370, 25, 25}, (Vector2){0, 0}, 0.0f, WHITE);
            drawTextLabel("= Solid Pipe Obstacle", txtX, 372, 20, LIME);

            DrawRectangle(iconX, 405, 25, 25, SKYBLUE);
            DrawRectangleLines(iconX, 405, 25, 25, BLUE);
            drawTextLabel("= Moving Platforms (Stand on them!)", txtX, 407, 20, SKYBLUE);

            bool hBack = CheckCollisionPointRec(mousePoint, btnBack);
            DrawRectangleRounded(btnBack, 0.3f, 0, hBack ? LIGHTGRAY : RAYWHITE);
            if (hBack)
                DrawRectangleRoundedLinesEx(btnBack, 0.3f, 0, 3.0f, GOLD);
            drawButtonLabel(btnBack, "BACK", 20, BLACK);
            if (click && hBack)
                menuState = 0;
        }
        // State 2: Leaderboard
        else if (menuState == 2) {
            Rectangle boardBg = {SCREEN_WIDTH / 2.0f - 250.0f, 160.0f, 500.0f, 270.0f};
            DrawRectangleRounded(boardBg, 0.1f, 0, Fade(BLACK, 0.7f));
            DrawRectangleRoundedLinesEx(boardBg, 0.1f, 0, 3.0f, LIGHTGRAY);

            drawTextLabel("TOP 5 CHAMPIONS",
                          SCREEN_WIDTH / 2 - MeasureText("TOP 5 CHAMPIONS", 30) / 2, 175, 30, GOLD);

            drawTextLabel("RANK", SCREEN_WIDTH / 2 - 180, 220, 20, GRAY);
            drawTextLabel("PLAYER", 290, 220, 20, GRAY);
            drawTextLabel("SCORE", SCREEN_WIDTH / 2 + 60, 220, 20, GRAY);
            drawTextLabel("TIME", SCREEN_WIDTH / 2 + 160, 220, 20, GRAY);

            DrawLine(SCREEN_WIDTH / 2 - 190, 245, SCREEN_WIDTH / 2 + 210, 245, GRAY);

            int scoreCenter = (SCREEN_WIDTH / 2 + 60) + (MeasureText("SCORE", 20) / 2);
            int timeCenter = (SCREEN_WIDTH / 2 + 160) + (MeasureText("TIME", 20) / 2);

            if (scoresCount == 0) {
                drawTextLabel("No scores yet!",
                              SCREEN_WIDTH / 2 - MeasureText("No scores yet!", 20) / 2, 280, 20,
                              LIGHTGRAY);
            } else {
                // Loop through parsed scores and display them
                for (int i = 0; i < scoresCount; i++) {
                    int yPos = 260 + (i * 32);
                    Color rColor = (i == 0)   ? GOLD
                                   : (i == 1) ? LIGHTGRAY
                                   : (i == 2) ? (Color){205, 127, 50, 255}
                                              : WHITE;

                    // Draw custom crown icon for top 3
                    if (i < 3) {
                        int cx = SCREEN_WIDTH / 2 - 205;
                        int cy = yPos + 2;
                        DrawRectangle(cx, cy + 10, 16, 4, rColor);
                        DrawTriangle((Vector2){cx, cy + 10}, (Vector2){cx + 5, cy + 10},
                                     (Vector2){cx, cy}, rColor);
                        DrawTriangle((Vector2){cx + 4, cy + 10}, (Vector2){cx + 12, cy + 10},
                                     (Vector2){cx + 8, cy - 2}, rColor);
                        DrawTriangle((Vector2){cx + 11, cy + 10}, (Vector2){cx + 16, cy + 10},
                                     (Vector2){cx + 16, cy}, rColor);
                    }

                    drawTextLabel(TextFormat("#%d", i + 1), SCREEN_WIDTH / 2 - 170, yPos, 20,
                                  rColor);
                    drawPlayerLabel(topScores[i].name, 290, yPos, 150, rColor);

                    const char *scoreStr = TextFormat("%d", topScores[i].score);
                    const char *timeStr = TextFormat("%ds", topScores[i].timeTaken);
                    int scoreX = scoreCenter - (MeasureText(scoreStr, 20) / 2);
                    int timeX = timeCenter - (MeasureText(timeStr, 20) / 2);

                    drawTextLabel(scoreStr, scoreX, yPos, 20, rColor);
                    drawTextLabel(timeStr, timeX, yPos, 20, rColor);
                }
            }

            bool hBack = CheckCollisionPointRec(mousePoint, btnBack);
            DrawRectangleRounded(btnBack, 0.3f, 0, hBack ? LIGHTGRAY : RAYWHITE);
            if (hBack)
                DrawRectangleRoundedLinesEx(btnBack, 0.3f, 0, 3.0f, GOLD);
            drawButtonLabel(btnBack, "BACK", 20, BLACK);
            if (click && hBack)
                menuState = 0;
        }
        // State 3: local player name. The game never collects credentials.
        else if (menuState == 3) {
            Rectangle profileBg = {200, 155, 400, 300};
            DrawRectangleRounded(profileBg, .1f, 8, Fade(BLACK, .72f));
            DrawRectangleRoundedLinesEx(profileBg, .1f, 8, 3, GOLD);
            drawCenteredText("CHOOSE PLAYER", 400, 179, 27, GOLD);
            drawCenteredText("Your name on the leaderboard", 400, 220, 14, RAYWHITE);
            drawCenteredText(TextFormat("Player name (%d/%d)", *letterCount, MAX_NAME_LEN), 400,
                             251, 16, LIGHTGRAY);
            DrawRectangleRounded(boxName, .3f, 8, WHITE);
            DrawRectangleRoundedLinesEx(boxName, .3f, 8, 2, GOLD);
            int width = MeasureText(current_player, 24);
            if (nameSelected && width)
                DrawRectangle(400 - width / 2 - 2, 288, width + 4, 28, Fade(SKYBLUE, .45f));
            drawCenteredText(current_player, 400, 290, 24, BLACK);
            if (!nameSelected && (int)(time * 2) % 2 == 0)
                drawTextLabel("_", 400 + width / 2 + 2, 290, 24, MAROON);
            drawCenteredText(nameError ? "Enter a name to start." : "Letters, numbers, _ and -",
                             400, 338, 13, nameError ? ORANGE : LIGHTGRAY);
            bool hStart = CheckCollisionPointRec(mousePoint, btnStart);
            DrawRectangleRounded(btnStart, .3f, 8, hStart ? LIME : GREEN);
            if (hStart)
                DrawRectangleRoundedLinesEx(btnStart, .3f, 8, 3, GOLD);
            drawButtonLabel(btnStart, "START GAME", 20, BLACK);
            if ((click && hStart) || (!openedProfile && IsKeyPressed(KEY_ENTER))) {
                if (validPlayerName(current_player)) {
                    savePlayerName(current_player);
                    *inMenu = false;
                } else
                    nameError = true;
            }
            drawCenteredText("Press Enter to play", 400, 429, 12, Fade(RAYWHITE, .65f));
            bool hBack = CheckCollisionPointRec(mousePoint, btnBack);
            DrawRectangleRounded(btnBack, .3f, 8, hBack ? LIGHTGRAY : RAYWHITE);
            drawButtonLabel(btnBack, "BACK", 20, BLACK);
            if (click && hBack)
                menuState = 0;
        }
        // State 4: music, effects and the original three themes.
        else if (menuState == 4) {
            Rectangle settingsBg = {200, 155, 400, 285};
            DrawRectangleRounded(settingsBg, .1f, 8, Fade(BLACK, .72f));
            DrawRectangleRoundedLinesEx(settingsBg, .1f, 8, 3, SKYBLUE);
            drawCenteredText("SETTINGS", 400, 177, 30, SKYBLUE);
            Rectangle controls[3] = {btnToggleMusic, btnToggleEffects, btnToggleTheme};
            const char *theme = *currentTheme == 0   ? "SUNSET"
                                : *currentTheme == 1 ? "MIDNIGHT"
                                                     : "FOREST";
            const char *labels[3] = {*musicOn ? "MUSIC: ON" : "MUSIC: OFF",
                                     *effectsOn ? "EFFECTS: ON" : "EFFECTS: OFF",
                                     TextFormat("THEME: %s", theme)};
            for (int i = 0; i < 3; i++) {
                bool hover = CheckCollisionPointRec(mousePoint, controls[i]);
                DrawRectangleRounded(controls[i], .3f, 8, hover ? LIGHTGRAY : RAYWHITE);
                if (hover)
                    DrawRectangleRoundedLinesEx(controls[i], .3f, 8, 3, GOLD);
                drawButtonLabel(controls[i], labels[i], 20, BLACK);
                if (click && hover) {
                    if (i == 0) {
                        *musicOn = !*musicOn;
                        if (IsSoundValid(bgm))
                            SetSoundVolume(bgm, *musicOn ? .25f : 0);
                    }
                    if (i == 1)
                        *effectsOn = !*effectsOn;
                    if (i == 2)
                        *currentTheme = (*currentTheme + 1) % 3;
                    preferencesSaved = savePreferences(*currentTheme, *musicOn, *effectsOn);
                }
            }
            drawCenteredText(preferencesSaved ? "Your choices are remembered."
                                              : "Preferences could not be saved.",
                             400, 414, 12, preferencesSaved ? LIGHTGRAY : ORANGE);
            bool hBack = CheckCollisionPointRec(mousePoint, btnBack);
            DrawRectangleRounded(btnBack, .3f, 8, hBack ? LIGHTGRAY : RAYWHITE);
            drawButtonLabel(btnBack, "BACK", 20, BLACK);
            if (click && hBack)
                menuState = 0;
        }

        EndDrawing();
    }

    // --- SAFE MEMORY CLEANUP ---
    UnloadTexture(debuffTex);
    UnloadTexture(scoreTex);
    UnloadTexture(buffTex);
    UnloadTexture(pipeTex);
    UnloadTexture(confuseTex);
}

// Executes the active platforming logic, rendering, and physics for a specific level
void runGameLevel(int currentLevel, Player *player, GameState *gameState, Tile tiles[],
                  int *tileCount, char *current_player, Sound bgm, Sound pickupSound,
                  bool effectsOn, int currentTheme) {
    char levelFile[32];
    sprintf(levelFile, "level%d.txt", currentLevel);

    loadLevel(levelFile, tiles, tileCount);
    if (*tileCount == 0) {
        showProblem(bgm, "Could not load this level. Check its text file.");
        return;
    }
    const int levelStartScore = player->score;
    float worldWidth = levelWidth(tiles, *tileCount);

    // --- LOAD LEVEL TEXTURES ---
    Texture2D scoreTex = LoadTexture("score.png");
    Texture2D debuffTex = LoadTexture("debuff.png");
    Texture2D buffTex = LoadTexture("buff.png");
    Texture2D pipeTex = LoadTexture("pipe.png");
    Texture2D brickTex = LoadTexture("brick.png");
    Texture2D confuseTex = LoadTexture("confuse.png");

    if (!scoreTex.id || !debuffTex.id || !buffTex.id || !pipeTex.id || !brickTex.id ||
        !confuseTex.id) {
        showProblem(bgm, "A PNG asset is missing. Keep the original files together.");
        *tileCount = 0;
        if (scoreTex.id)
            UnloadTexture(scoreTex);
        if (debuffTex.id)
            UnloadTexture(debuffTex);
        if (buffTex.id)
            UnloadTexture(buffTex);
        if (pipeTex.id)
            UnloadTexture(pipeTex);
        if (brickTex.id)
            UnloadTexture(brickTex);
        if (confuseTex.id)
            UnloadTexture(confuseTex);
        return;
    }
    float camera_x = 0.0f;
    double accumulator = 0.0;
    float previousX = player->x, previousY = player->y;
    bool paused = false;
    float retryDelay = 0.0f;
    int retryCount = 0;

    // --- GAMEPLAY LOOP ---
    while (!gameState->gameWon && !gameState->returnToMenu && !WindowShouldClose()) {
        serviceMusic(bgm);

        float frame = fminf(GetFrameTime(), 0.10f);
        if (IsKeyPressed(KEY_P) || IsKeyPressed(KEY_ESCAPE)) {
            paused = !paused;
            accumulator = 0;
        }
        if (!IsWindowFocused())
            paused = true;
        if (paused && IsKeyPressed(KEY_M))
            gameState->returnToMenu = true;
        if ((IsKeyPressed(KEY_R) || gameState->restartRequested) && !gameState->gameWon) {
            resetAttempt(currentLevel, levelStartScore, player, gameState, tiles, tileCount);
            previousX = player->x;
            previousY = player->y;
            camera_x = 0;
            accumulator = 0;
            retryDelay = 0;
            paused = false;
            retryCount = gameState->deaths;
        }
        if (!paused && !gameState->returnToMenu) {
            if (gameState->gameOver) {
                if (retryDelay == 0)
                    retryDelay = 0.45f;
                retryDelay -= frame;
                gameState->elapsed += frame;
                if (retryDelay <= 0) {
                    resetAttempt(currentLevel, levelStartScore, player, gameState, tiles,
                                 tileCount);
                    previousX = player->x;
                    previousY = player->y;
                    camera_x = 0;
                    accumulator = 0;
                    retryDelay = 0;
                    retryCount = gameState->deaths;
                }
            } else {
                handleInput(player);
                accumulator += frame;
                while (accumulator >= FIXED_STEP && !gameState->gameOver) {
                    previousX = player->x;
                    previousY = player->y;
                    int scoreBefore = player->score;
                    updatePhysics(gameState, player, tiles, *tileCount, (float)FIXED_STEP);
                    if (effectsOn && player->score > scoreBefore && IsSoundValid(pickupSound))
                        PlaySound(pickupSound);
                    accumulator -= FIXED_STEP;
                }
            }
        }
        double time = gameState->physicsTime;
        float alpha = (paused || gameState->gameOver) ? 1.0f : (float)(accumulator / FIXED_STEP);
        float target = fmaxf(0, fminf(player->x - 400, worldWidth - SCREEN_WIDTH));
        if (!paused)
            camera_x += (target - camera_x) * (1 - expf(-12 * frame));

        BeginDrawing();

        // --- RENDER DYNAMIC LEVEL BACKGROUND ---
        Color topColor, bottomColor;
        if (currentTheme == 0) {
            topColor = ORANGE;
            bottomColor = PINK;
        } else if (currentTheme == 1) {
            topColor = DARKBLUE;
            bottomColor = BLACK;
        } else {
            topColor = DARKGREEN;
            bottomColor = LIME;
        }

        DrawRectangleGradientV(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, topColor, bottomColor);

        // Apply distinct parallax multiplier speeds
        float parallax1 = camera_x * 0.05f;
        float parallax2 = camera_x * 0.1f;

        float cloud1X = SCREEN_WIDTH - fmod((time * 25.0) + parallax1, SCREEN_WIDTH + 200);
        float cloud2X = SCREEN_WIDTH - fmod((time * 15.0) + parallax2, SCREEN_WIDTH + 300);

        DrawRectangle(cloud1X, 80, 120, 40, Fade(WHITE, 0.4f));
        DrawRectangle(cloud1X + 20, 60, 80, 40, Fade(WHITE, 0.4f));
        DrawRectangle(cloud2X, 150, 100, 30, Fade(WHITE, 0.2f));
        DrawRectangle(cloud2X + 10, 130, 60, 30, Fade(WHITE, 0.2f));

        // --- RENDER TILE GRID ---
        for (int i = 0; i < *tileCount; i++) {
            if (!tiles[i].active)
                continue;

            float tileX = tiles[i].previousX + (tiles[i].x - tiles[i].previousX) * alpha;
            int drawX = (int)(tileX - camera_x);
            int drawY = (int)tiles[i].y;

            if (tiles[i].type == TILE_GROUND) {
                DrawRectangle(drawX, drawY, tiles[i].width, tiles[i].height, BROWN);
                DrawRectangleLines(drawX, drawY, tiles[i].width, tiles[i].height, DARKBROWN);
            } else if (tiles[i].type == TILE_GOAL) {
                DrawRectangle(drawX + 4, drawY - 20, 4, 70, WHITE);
                DrawTriangle((Vector2){drawX + 8, drawY - 20}, (Vector2){drawX + 8, drawY + 10},
                             (Vector2){drawX + 42, drawY - 5}, GOLD);
            } else if (tiles[i].type == TILE_BRICK) {
                DrawTextureEx(brickTex, (Vector2){drawX, drawY}, 0.0f, 0.5f, WHITE);
            } else if (tiles[i].type == TILE_MOVING) {
                DrawRectangle(drawX, drawY, tiles[i].width, tiles[i].height, SKYBLUE);
                DrawRectangleLines(drawX, drawY, tiles[i].width, tiles[i].height, BLUE);
                DrawRectangle(drawX + 5, drawY + 5, tiles[i].width - 10, tiles[i].height - 10,
                              BLUE);
            } else if (tiles[i].type == TILE_PIPE) {
                DrawTextureEx(pipeTex, (Vector2){drawX, drawY}, 0.0f, 0.5f, WHITE);
            } else if (tiles[i].type == TILE_SCORE) {
                DrawTextureEx(scoreTex, (Vector2){drawX, drawY}, 0.0f, 0.5f, WHITE);
            } else if (tiles[i].type == TILE_BUFF) {
                DrawTextureEx(buffTex, (Vector2){drawX, drawY}, 0.0f, 0.5f, WHITE);
            } else if (tiles[i].type == TILE_DEBUFF) {
                DrawTextureEx(debuffTex, (Vector2){drawX, drawY}, 0.0f, 0.5f, WHITE);
            } else if (tiles[i].type == TILE_CONFUSE) {
                DrawTextureEx(confuseTex, (Vector2){drawX, drawY}, 0.0f, 0.5f, WHITE);
            }
        }

        // --- RENDER PLAYER ---
        int pDrawX = (int)(previousX + (player->x - previousX) * alpha - camera_x);
        int pDrawY = (int)(previousY + (player->y - previousY) * alpha);

        Color hatColor, shirtColor, pantsColor;
        if (currentTheme == 0) {
            hatColor = MAROON;
            shirtColor = RED;
            pantsColor = DARKBLUE;
        } else if (currentTheme == 1) {
            hatColor = BLUE;
            shirtColor = PURPLE;
            pantsColor = DARKGRAY;
        } else {
            hatColor = ORANGE;
            shirtColor = GREEN;
            pantsColor = DARKBROWN;
        }

        // Dynamically alter character graphics based on status effects
        if (player->debuff_timer > 0)
            shirtColor = PURPLE;
        else if (player->buff_timer > 0)
            shirtColor = GREEN;
        else if (player->confuse_timer > 0)
            shirtColor = YELLOW;

        DrawRectangle(pDrawX + 5, pDrawY, 30, 10, hatColor);
        DrawRectangle(pDrawX + 10, pDrawY + 10, 20, 15, RAYWHITE);
        DrawRectangle(pDrawX + 22, pDrawY + 12, 5, 5, BLACK);
        DrawRectangle(pDrawX + 5, pDrawY + 25, 30, 15, shirtColor);
        DrawRectangle(pDrawX + 10, pDrawY + 40, 20, 10, pantsColor);

        // Render HUD
        DrawRectangleRounded((Rectangle){6, 6, 788, 55}, 0.12f, 6, Fade(BLACK, 0.65f));
        drawTextLabel(TextFormat("%s  |  Level %d  |  Score: %d  |  Time: %.1fs", current_player,
                                 currentLevel, player->score, gameState->elapsed),
                      16, 14, 19, WHITE);
        drawTextLabel(
            TextFormat("ARROWS / A,D move   SPACE jump   P pause   R retry   |   Retries: %d",
                       retryCount),
            16, 40, 12, LIGHTGRAY);
        if (player->debuff_timer > 0 || player->buff_timer > 0 || player->confuse_timer > 0)
            DrawRectangleRounded((Rectangle){6, 68, 788, 27}, .15f, 6, Fade(BLACK, .65f));
        int effectX = 12;
        if (player->debuff_timer > 0) {
            drawTextLabel(TextFormat("SLOWED %.1fs", fmax(0, player->debuff_timer - time)), effectX,
                          75, 17, PURPLE);
            effectX += 175;
        }
        if (player->buff_timer > 0) {
            drawTextLabel(TextFormat("JUMP BOOST %.1fs", fmax(0, player->buff_timer - time)),
                          effectX, 75, 17, GREEN);
            effectX += 205;
        }
        if (player->confuse_timer > 0)
            drawTextLabel(TextFormat("REVERSED %.1fs", fmax(0, player->confuse_timer - time)),
                          effectX, 75, 17, ORANGE);
        for (int i = 0; i < MAX_POPUPS; i++) {
            PointPopup *popup = &gameState->popups[i];
            if (popup->remaining <= 0)
                continue;
            float progress = 1 - popup->remaining / 0.8f;
            float x = popup->x - camera_x, y = popup->y - progress * 48;
            Color tint = Fade(GOLD, fminf(1, popup->remaining * 3));
            if (progress < 0.45f) {
                float size = 32 + progress * 55;
                DrawTexturePro(scoreTex,
                               (Rectangle){0, 0, (float)scoreTex.width, (float)scoreTex.height},
                               (Rectangle){x - size / 2, y - size / 2, size, size}, (Vector2){0, 0},
                               0, Fade(WHITE, 1 - progress / 0.45f));
            }
            DrawCircleLines((int)x, (int)y, 10 + progress * 27, tint);
            for (int dot = 0; dot < 6; dot++) {
                float angle = (float)dot * PI / 3;
                DrawCircle((int)(x + cosf(angle) * progress * 43),
                           (int)(y + sinf(angle) * progress * 43), 2, tint);
            }
            drawTextLabel("+50", (int)x - 18 + 1, (int)y - 20 + 1, 21,
                          Fade(BLACK, popup->remaining));
            drawTextLabel("+50", (int)x - 18, (int)y - 20, 21, tint);
        }
        if (gameState->gameOver && !gameState->gameWon) {
            DrawRectangle(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, Fade(BLACK, .4f));
            drawTextLabel("ONE MORE TRY!", SCREEN_WIDTH / 2 - MeasureText("ONE MORE TRY!", 35) / 2,
                          255, 35, WHITE);
        }
        if (paused) {
            DrawRectangle(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, Fade(BLACK, .65f));
            drawTextLabel("PAUSED", SCREEN_WIDTH / 2 - MeasureText("PAUSED", 40) / 2, 150, 40,
                          GOLD);
            Rectangle actions[3] = {{300, 240, 200, 45}, {300, 305, 200, 45}, {300, 370, 200, 45}};
            const char *labels[3] = {"RESUME", "RETRY LEVEL", "MAIN MENU"};
            Vector2 mouse = GetMousePosition();
            for (int i = 0; i < 3; i++) {
                bool hover = CheckCollisionPointRec(mouse, actions[i]);
                DrawRectangleRounded(actions[i], .3f, 6, hover ? LIME : RAYWHITE);
                drawCenteredText(labels[i], (int)(actions[i].x + actions[i].width / 2),
                                 (int)(actions[i].y + (actions[i].height - 20) / 2), 20, BLACK);
                if (hover && IsMouseButtonPressed(MOUSE_LEFT_BUTTON)) {
                    if (i == 0) {
                        paused = false;
                        accumulator = 0;
                    }
                    if (i == 1)
                        gameState->restartRequested = true;
                    if (i == 2)
                        gameState->returnToMenu = true;
                }
            }
            drawCenteredText("P / ESC: resume    R: retry    M: menu", SCREEN_WIDTH / 2, 455, 16,
                             WHITE);
        }
        EndDrawing();
    }

    // --- CLEAN UP LEVEL TEXTURES ---
    UnloadTexture(scoreTex);
    UnloadTexture(debuffTex);
    UnloadTexture(buffTex);
    UnloadTexture(pipeTex);
    UnloadTexture(brickTex);
    UnloadTexture(confuseTex);
}

// Executes rendering and state branching based on victory or defeat condition
void runEndScreen(int *currentLevel, Player *player, GameState *gameState, int *totalScore,
                  double *totalTime, char *current_player, bool *keepPlaying, bool *running,
                  Sound bgm, int currentTheme) {
    double cumulativeTime = *totalTime + gameState->elapsed;
    int recordStatus = 0;
    if (gameState->gameWon) {
        recordStatus = updateLeaderboard(dataPath("leaderboard.txt"), current_player, player->score,
                                         (int)ceil(cumulativeTime))
                           ? 1
                           : -1;
    }

    bool quitFinal = false;
    while (!quitFinal && !WindowShouldClose()) {
        serviceMusic(bgm);
        double time = GetTime();

        // Check condition: A player can only progress if they won AND haven't exceeded max levels
        bool canAdvance = (gameState->gameWon && *currentLevel < MAX_LEVELS);

        float btnWidth = 200.0f;
        float btnHeight = 45.0f;
        float btnX = SCREEN_WIDTH / 2.0f - btnWidth / 2.0f;

        // Next button is dynamically positioned/hidden depending on canAdvance state
        Rectangle btnNext = {btnX, canAdvance ? 330.0f : -100.0f, btnWidth, btnHeight};
        Rectangle btnRetry = {btnX, canAdvance ? 390.0f : 360.0f, btnWidth, btnHeight};
        Rectangle btnMenu = {btnX, canAdvance ? 450.0f : 420.0f, btnWidth, btnHeight};

        Vector2 mousePoint = GetMousePosition();
        bool click = IsMouseButtonPressed(MOUSE_LEFT_BUTTON);

        bool hNext = canAdvance && CheckCollisionPointRec(mousePoint, btnNext);
        bool hRetry = CheckCollisionPointRec(mousePoint, btnRetry);
        bool hMenu = CheckCollisionPointRec(mousePoint, btnMenu);

        // Branch 1: Progress to Next Level
        if ((click && hNext) || (canAdvance && (IsKeyPressed(KEY_N) || IsKeyPressed(KEY_ENTER) ||
                                                IsKeyPressed(KEY_SPACE)))) {
            (*currentLevel)++;
            *totalScore = player->score;
            *totalTime += gameState->elapsed;
            quitFinal = true;
        }
        // Branch 2: Restart the same level
        else if ((click && hRetry) || IsKeyPressed(KEY_R)) {
            *totalTime += gameState->elapsed;
            quitFinal = true;
        }
        // Branch 3: Hard exit gameplay loop and return to hub menu
        else if ((click && hMenu) || (IsKeyPressed(KEY_M) || IsKeyPressed(KEY_ESCAPE))) {
            quitFinal = true;
            *keepPlaying = false;
        }

        BeginDrawing();

        Color topColor, bottomColor;
        if (currentTheme == 0) {
            topColor = ORANGE;
            bottomColor = PINK;
        } else if (currentTheme == 1) {
            topColor = DARKBLUE;
            bottomColor = BLACK;
        } else {
            topColor = DARKGREEN;
            bottomColor = LIME;
        }
        DrawRectangleGradientV(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, topColor, bottomColor);

        float cloud1X = SCREEN_WIDTH - fmod((time * 25.0), SCREEN_WIDTH + 400);
        float cloud2X = SCREEN_WIDTH - fmod((time * 15.0) + 300.0, SCREEN_WIDTH + 400);
        DrawRectangle(cloud1X, 80, 120, 40, Fade(WHITE, 0.4f));
        DrawRectangle(cloud1X + 20, 60, 80, 40, Fade(WHITE, 0.4f));
        DrawRectangle(cloud2X, 150, 100, 30, Fade(WHITE, 0.2f));
        DrawRectangle(cloud2X + 10, 130, 60, 30, Fade(WHITE, 0.2f));

        DrawRectangle(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, Fade(BLACK, 0.6f));

        int titleY = 120 + (int)(cos(time * 3.0) * 5.0);

        // Display unique graphics and stats based on end state condition
        if (gameState->gameWon && *currentLevel == MAX_LEVELS) {
            drawTextLabel("GRAND CHAMPION!",
                          SCREEN_WIDTH / 2 - MeasureText("GRAND CHAMPION!", 45) / 2 + 4, titleY + 4,
                          45, Fade(BLACK, 0.8f));
            drawTextLabel("GRAND CHAMPION!",
                          SCREEN_WIDTH / 2 - MeasureText("GRAND CHAMPION!", 45) / 2, titleY, 45,
                          GOLD);
            drawTextLabel(TextFormat("Final Score: %d", player->score),
                          SCREEN_WIDTH / 2 -
                              MeasureText(TextFormat("Final Score: %d", player->score), 30) / 2,
                          210, 30, WHITE);
            drawTextLabel(
                TextFormat("Total Time: %.1f seconds", cumulativeTime),
                SCREEN_WIDTH / 2 -
                    MeasureText(TextFormat("Total Time: %.1f seconds", cumulativeTime), 30) / 2,
                250, 30, WHITE);
        } else {
            if (gameState->gameWon) {
                drawTextLabel("LEVEL COMPLETE!",
                              SCREEN_WIDTH / 2 - MeasureText("LEVEL COMPLETE!", 45) / 2 + 4,
                              titleY + 4, 45, Fade(BLACK, 0.8f));
                drawTextLabel("LEVEL COMPLETE!",
                              SCREEN_WIDTH / 2 - MeasureText("LEVEL COMPLETE!", 45) / 2, titleY, 45,
                              GOLD);
            } else {
                drawTextLabel("TRY AGAIN!",
                              SCREEN_WIDTH / 2 - MeasureText("TRY AGAIN!", 45) / 2 + 4, titleY + 4,
                              45, Fade(BLACK, 0.8f));
                drawTextLabel("TRY AGAIN!", SCREEN_WIDTH / 2 - MeasureText("TRY AGAIN!", 45) / 2,
                              titleY, 45, RED);
            }

            drawTextLabel(TextFormat("Run Score: %d", player->score),
                          SCREEN_WIDTH / 2 -
                              MeasureText(TextFormat("Run Score: %d", player->score), 25) / 2,
                          210, 25, WHITE);
            drawTextLabel(
                TextFormat("Run Time: %.1f seconds", cumulativeTime),
                SCREEN_WIDTH / 2 -
                    MeasureText(TextFormat("Run Time: %.1f seconds", cumulativeTime), 25) / 2,
                250, 25, WHITE);
        }

        if (canAdvance) {
            DrawRectangleRounded(btnNext, 0.3f, 0, hNext ? YELLOW : GOLD);
            if (hNext)
                DrawRectangleRoundedLinesEx(btnNext, 0.3f, 0, 4.0f, WHITE);
            drawTextLabel("NEXT LEVEL", SCREEN_WIDTH / 2 - MeasureText("NEXT LEVEL", 20) / 2,
                          btnNext.y + 14, 20, BLACK);
        }

        DrawRectangleRounded(btnRetry, 0.3f, 0, hRetry ? LIME : GREEN);
        if (hRetry)
            DrawRectangleRoundedLinesEx(btnRetry, 0.3f, 0, 4.0f, WHITE);
        drawTextLabel("RETRY LEVEL", SCREEN_WIDTH / 2 - MeasureText("RETRY LEVEL", 20) / 2,
                      btnRetry.y + 14, 20, BLACK);

        DrawRectangleRounded(btnMenu, 0.3f, 0, hMenu ? WHITE : RAYWHITE);
        if (hMenu)
            DrawRectangleRoundedLinesEx(btnMenu, 0.3f, 0, 4.0f, RED);
        drawTextLabel("MAIN MENU", SCREEN_WIDTH / 2 - MeasureText("MAIN MENU", 20) / 2,
                      btnMenu.y + 14, 20, BLACK);

        drawCenteredText(canAdvance ? "ENTER / SPACE: next   R: retry   M: menu"
                                    : "R: retry   M / ESC: menu",
                         SCREEN_WIDTH / 2, 550, 16, WHITE);
        if (recordStatus != 0)
            drawCenteredText(recordStatus > 0 ? "Best score saved."
                                              : "Could not save. Existing records were preserved.",
                             SCREEN_WIDTH / 2, 580, 14, recordStatus > 0 ? LIME : ORANGE);
        EndDrawing();
    }

    if (WindowShouldClose())
        *running = false;
}

// Maps keyboard states to physics variables
void handleInput(Player *player) {
    bool left = IsKeyDown(KEY_LEFT) || IsKeyDown(KEY_A);
    bool right = IsKeyDown(KEY_RIGHT) || IsKeyDown(KEY_D);
    player->moveInput = (float)(right - left);
    if (IsKeyPressed(KEY_SPACE) || IsKeyPressed(KEY_W) || IsKeyPressed(KEY_UP))
        player->jump_buffer = 0.12f;
}

// Parses map design from an external text file into the Tile array
void loadLevel(const char *filename, Tile tiles[], int *tileCount) {
    *tileCount = 0;
    FILE *file = fopen(filename, "rb");
    if (!file)
        return;
    int row = 0, col = 0, width = 0, c;
    bool okay = true, hasGoal = false;
    while ((c = fgetc(file)) != EOF) { // int can distinguish every byte from EOF.
        if (c == '\r')
            continue;
        if (c == '\n') {
            if (!col || (width && col != width)) {
                okay = false;
                break;
            }
            width = col;
            row++;
            col = 0;
            continue;
        }
        if (col >= 200 || row >= SCREEN_HEIGHT / TILE_SIZE) {
            okay = false;
            break;
        }
        if (c != '.') {
            TileType type;
            switch (c) {
            case 'G':
                type = TILE_GROUND;
                break;
            case 'B':
                type = TILE_BRICK;
                break;
            case 'P':
                type = TILE_PIPE;
                break;
            case 'S':
                type = TILE_SCORE;
                break;
            case 'F':
                type = TILE_GOAL;
                hasGoal = true;
                break;
            case 'D':
                type = TILE_DEBUFF;
                break;
            case 'U':
                type = TILE_BUFF;
                break;
            case 'M':
                type = TILE_MOVING;
                break;
            case 'C':
                type = TILE_CONFUSE;
                break;
            default:
                type = TILE_GROUND;
                okay = false;
                break;
            }
            if (!okay || *tileCount >= MAX_TILES) {
                okay = false;
                break;
            }
            float x = (float)(col * TILE_SIZE), y = (float)(row * TILE_SIZE);
            tiles[(*tileCount)++] = (Tile){x, y, x, TILE_SIZE, TILE_SIZE, type, true, x};
        }
        col++;
    }
    if (ferror(file))
        okay = false;
    fclose(file);
    if (col) {
        if (width && col != width)
            okay = false;
        else {
            width = col;
            row++;
        }
    }
    if (!width || !row)
        okay = false;
    // The original maps have no F. Add a flag at their original finish position
    // without rewriting any map cells or changing their routes.
    if (okay && !hasGoal) {
        float floorY = SCREEN_HEIGHT;
        bool found = false;
        for (int i = 0; i < *tileCount; i++)
            if (solidTile(tiles[i].type) && tiles[i].type != TILE_MOVING && WIN_X >= tiles[i].x &&
                WIN_X < tiles[i].x + tiles[i].width && tiles[i].y < floorY) {
                floorY = tiles[i].y;
                found = true;
            }
        if (!found || *tileCount >= MAX_TILES)
            okay = false;
        else
            tiles[(*tileCount)++] = (Tile){WIN_X,     floorY - TILE_SIZE, WIN_X, TILE_SIZE,
                                           TILE_SIZE, TILE_GOAL,          true,  WIN_X};
    }
    if (!okay)
        *tileCount = 0;
}

// Executes AABB Collision calculations, movement resolution, and item pickups
void updatePhysics(GameState *gameState, Player *player, Tile tiles[], int tileCount, float dt) {
    if (gameState->gameOver || dt <= 0 || dt > 0.05f)
        return;
    gameState->elapsed += dt;
    gameState->physicsTime += dt;
    gameState->timeUsed = (int)gameState->elapsed;
    double time = gameState->physicsTime;
    for (int i = 0; i < MAX_POPUPS; i++)
        gameState->popups[i].remaining = fmaxf(0, gameState->popups[i].remaining - dt);
    if (player->debuff_timer > 0 && time >= player->debuff_timer) {
        player->speed_mod = 1;
        player->debuff_timer = 0;
    }
    if (player->buff_timer > 0 && time >= player->buff_timer) {
        player->jump_mod = 1;
        player->buff_timer = 0;
    }
    if (player->confuse_timer > 0 && time >= player->confuse_timer)
        player->confuse_timer = 0;
    player->coyote_timer = !player->is_jumping ? 0.10f : fmaxf(0, player->coyote_timer - dt);
    // Select exactly one OLD supporting platform, including a trailing-edge rider.
    int support = -1;
    if (!player->is_jumping) {
        if (player->support_tile >= 0 && player->support_tile < tileCount &&
            tiles[player->support_tile].type == TILE_MOVING)
            support = player->support_tile;
        else
            for (int i = 0; i < tileCount; i++) {
                Tile *t = &tiles[i];
                if (t->type == TILE_MOVING && fabsf(player->y + player->height - t->y) < 0.1f &&
                    player->x + player->width > t->x && player->x < t->x + t->width) {
                    support = i;
                    break;
                }
            }
    }
    float carried = 0;
    for (int i = 0; i < tileCount; i++) {
        Tile *t = &tiles[i];
        t->previousX = t->x;
        if (t->type != TILE_MOVING)
            continue;
        float old = t->x;
        t->x = t->startX + sinf((float)time * 2) * 100;
        if (i == support)
            carried = t->x - old;
        else if (overlaps(player, t))
            player->x = t->x > old ? t->x + t->width : t->x - player->width;
    }
    if (player->jump_buffer > 0 && player->coyote_timer > 0) {
        player->y_velocity = -720 * player->jump_mod;
        player->is_jumping = true;
        player->support_tile = -1;
        player->coyote_timer = 0;
        player->jump_buffer = 0;
    } else
        player->jump_buffer = fmaxf(0, player->jump_buffer - dt);
    player->x_velocity =
        player->moveInput * 300 * player->speed_mod * (player->confuse_timer > 0 ? -1 : 1);
    float dx = player->x_velocity * dt + carried;
    player->x += dx;
    for (int i = 0; i < tileCount; i++) {
        Tile *t = &tiles[i];
        if (!solidTile(t->type) || !overlaps(player, t))
            continue;
        if (dx > 0)
            player->x = fminf(player->x, t->x - player->width);
        else if (dx < 0)
            player->x = fmaxf(player->x, t->x + t->width);
    }
    player->x = fmaxf(0, fminf(player->x, levelWidth(tiles, tileCount) - player->width));
    player->y_velocity = fminf(1200, player->y_velocity + GRAVITY * dt);
    player->y += player->y_velocity * dt;
    player->is_jumping = true;
    player->support_tile = -1;
    for (int i = 0; i < tileCount; i++) {
        Tile *t = &tiles[i];
        if (!solidTile(t->type) || !overlaps(player, t))
            continue;
        if (player->y_velocity > 0) {
            player->y = fminf(player->y, t->y - player->height);
            player->y_velocity = 0;
            player->is_jumping = false;
            player->support_tile = i;
        } else if (player->y_velocity < 0) {
            player->y = fmaxf(player->y, t->y + t->height);
            player->y_velocity = 0;
        }
    }
    if (player->y > SCREEN_HEIGHT) {
        gameState->gameOver = true;
        gameState->gameWon = false;
        return;
    }
    for (int i = 0; i < tileCount; i++) {
        Tile *t = &tiles[i];
        if (!t->active || !overlaps(player, t))
            continue;
        if (t->type == TILE_SCORE) {
            t->active = false;
            player->score += 50;
            gameState->popups[gameState->nextPopup++ % MAX_POPUPS] =
                (PointPopup){t->x + 25, t->y + 25, 0.8f};
        } else if (t->type == TILE_DEBUFF) {
            t->active = false;
            player->speed_mod = .4f;
            player->debuff_timer = time + 3;
        } else if (t->type == TILE_BUFF) {
            t->active = false;
            player->jump_mod = 1.4f;
            player->buff_timer = time + 4;
        } else if (t->type == TILE_CONFUSE) {
            t->active = false;
            player->confuse_timer = time + 5;
        } else if (t->type == TILE_GOAL) {
            gameState->gameWon = true;
            gameState->gameOver = true;
        }
    }
}

// Retrieves only the top 5 scores from the text file for frontend menu rendering
int loadLeaderboardDisplay(const char *filename, LeaderboardEntry board[]) {
    LeaderboardEntry entries[MAX_SAVED_SCORES + 1];
    int count = 0;
    readBoard(filename, entries, &count);
    for (int i = 0; i < count - 1; i++)
        for (int j = 0; j < count - i - 1; j++)
            if (betterScore(entries[j + 1], entries[j])) {
                LeaderboardEntry temp = entries[j];
                entries[j] = entries[j + 1];
                entries[j + 1] = temp;
            }
    int shown = count < 5 ? count : 5;
    for (int i = 0; i < shown; i++)
        board[i] = entries[i];
    return shown;
}

// Processes internal Bubble Sorting of scores and commits to File I/O
bool updateLeaderboard(const char *filename, const char *playerName, int newScore, int timeTaken) {
    if (!validPlayerName(playerName) || newScore < 0 || timeTaken < 0)
        return false;
    LeaderboardEntry board[MAX_SAVED_SCORES + 1];
    int count = 0;
    if (!readBoard(filename, board, &count))
        return false; // Preserve damaged/unreadable originals.
    LeaderboardEntry candidate = {.score = newScore, .timeTaken = timeTaken};
    snprintf(candidate.name, sizeof(candidate.name), "%s", playerName);
    bool found = false;
    for (int i = 0; i < count; i++)
        if (!strcmp(board[i].name, playerName)) {
            if (betterScore(candidate, board[i]))
                board[i] = candidate;
            found = true;
            break;
        }
    if (!found)
        board[count++] = candidate; // The extra slot is used BEFORE sorting/trimming.
    for (int i = 0; i < count - 1; i++)
        for (int j = 0; j < count - i - 1; j++)
            if (betterScore(board[j + 1], board[j])) {
                LeaderboardEntry temporary = board[j];
                board[j] = board[j + 1];
                board[j + 1] = temporary;
            }
    if (count > MAX_SAVED_SCORES)
        count = MAX_SAVED_SCORES;
    char temporary[2048];
    FILE *file = temporaryFile(filename, temporary, sizeof(temporary));
    if (!file)
        return false;
    bool okay = true;
    for (int i = 0; i < count; i++)
        if (fprintf(file, "%s %d %d\n", board[i].name, board[i].score, board[i].timeTaken) < 0)
            okay = false;
    return commitFile(file, temporary, filename, okay);
}
