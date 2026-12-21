/* Test-only raylib stand-ins. Rendering and audio are verified separately. */
#ifndef QJ_TEST_RAYLIB_H
#define QJ_TEST_RAYLIB_H
#include <stdbool.h>
#include <stdarg.h>
#include <stdio.h>
typedef struct {
    float x, y;
} Vector2;
typedef struct {
    float x, y, width, height;
} Rectangle;
typedef struct {
    unsigned char r, g, b, a;
} Color;
typedef struct {
    unsigned int id;
    int width, height, mipmaps, format;
} Texture2D;
typedef struct {
    int unused;
} Music;
typedef struct {
    unsigned frameCount;
} Sound;
typedef struct {
    unsigned frameCount, sampleRate, sampleSize, channels;
    void *data;
} Wave;
#define PI 3.14159265358979323846
#define TEXTURE_FILTER_POINT 0
#define MOUSE_LEFT_BUTTON 0
enum {
    KEY_NULL = 0,
    KEY_TAB,
    KEY_BACKSPACE,
    KEY_ENTER,
    KEY_LEFT,
    KEY_RIGHT,
    KEY_SPACE,
    KEY_N,
    KEY_R,
    KEY_M,
    KEY_A,
    KEY_D,
    KEY_W,
    KEY_UP,
    KEY_P,
    KEY_ESCAPE,
    KEY_LEFT_CONTROL,
    KEY_RIGHT_CONTROL,
    KEY_LEFT_SUPER,
    KEY_RIGHT_SUPER
};
extern double review_time;
extern bool review_close;
extern int review_pressed, review_down;
static inline double GetTime(void) {
    return review_time;
}
static inline bool WindowShouldClose(void) {
    return review_close;
}
static inline bool IsKeyPressed(int k) {
    return review_pressed == k;
}
static inline bool IsKeyDown(int k) {
    return review_down == k;
}
static inline bool IsMouseButtonPressed(int k) {
    (void)k;
    return false;
}
static inline int GetCharPressed(void) {
    return 0;
}
static inline Vector2 GetMousePosition(void) {
    return (Vector2){0};
}
static inline bool CheckCollisionPointRec(Vector2 v, Rectangle r) {
    return v.x >= r.x && v.x <= r.x + r.width && v.y >= r.y && v.y <= r.y + r.height;
}
static inline Music LoadMusicStream(const char *s) {
    (void)s;
    return (Music){0};
}
static inline Texture2D LoadTexture(const char *s) {
    (void)s;
    return (Texture2D){1, 100, 100, 1, 0};
}
static inline Color Fade(Color c, float a) {
    c.a = (unsigned char)(255 * a);
    return c;
}
static inline int MeasureText(const char *s, int size) {
    int n = 0;
    while (*s++)
        n++;
    return n * size / 2;
}
static inline const char *TextFormat(const char *fmt, ...) {
    static char b[4][1024];
    static unsigned i = 0;
    char *r = b[i++ % 4];
    va_list a;
    va_start(a, fmt);
    vsnprintf(r, 1024, fmt, a);
    va_end(a);
    return r;
}
#define BLACK ((Color){0, 0, 0, 255})
#define BLANK ((Color){0, 0, 0, 255})
#define BLUE ((Color){0, 0, 0, 255})
#define BROWN ((Color){0, 0, 0, 255})
#define DARKBLUE ((Color){0, 0, 0, 255})
#define DARKBROWN ((Color){0, 0, 0, 255})
#define DARKGRAY ((Color){0, 0, 0, 255})
#define DARKGREEN ((Color){0, 0, 0, 255})
#define GOLD ((Color){0, 0, 0, 255})
#define GRAY ((Color){0, 0, 0, 255})
#define GREEN ((Color){0, 0, 0, 255})
#define LIGHTGRAY ((Color){0, 0, 0, 255})
#define LIME ((Color){0, 0, 0, 255})
#define MAROON ((Color){0, 0, 0, 255})
#define ORANGE ((Color){0, 0, 0, 255})
#define PINK ((Color){0, 0, 0, 255})
#define PURPLE ((Color){0, 0, 0, 255})
#define RAYWHITE ((Color){0, 0, 0, 255})
#define RED ((Color){0, 0, 0, 255})
#define SKYBLUE ((Color){0, 0, 0, 255})
#define WHITE ((Color){0, 0, 0, 255})
#define YELLOW ((Color){0, 0, 0, 255})
static inline void InitWindow(int w, int h, const char *t) {}
static inline void InitAudioDevice(void) {}
static inline void PlayMusicStream(Music m) {}
static inline void SetTargetFPS(int fps) {}
static inline void UnloadMusicStream(Music m) {}
static inline void CloseAudioDevice(void) {}
static inline void CloseWindow(void) {}
static inline void SetTextureFilter(Texture2D t, int f) {}
static inline void UpdateMusicStream(Music m) {}
static inline void BeginDrawing(void) {}
static inline void EndDrawing(void) {}
static inline void DrawRectangleGradientV(int x, int y, int w, int h, Color a, Color b) {}
static inline void DrawRectangle(int x, int y, int w, int h, Color c) {}
static inline void DrawRectangleLines(int x, int y, int w, int h, Color c) {}
static inline void DrawTexturePro(Texture2D t, Rectangle s, Rectangle d, Vector2 o, float r,
                                  Color c) {}
static inline void DrawText(const char *s, int x, int y, int fs, Color c) {}
static inline void DrawRectangleRounded(Rectangle r, float round, int seg, Color c) {}
static inline void DrawRectangleRoundedLinesEx(Rectangle r, float round, int seg, float thick,
                                               Color c) {}
static inline void DrawLine(int x, int y, int xx, int yy, Color c) {}
static inline void DrawTriangle(Vector2 a, Vector2 b, Vector2 c, Color color) {}
static inline void SetMasterVolume(float v) {}
static inline void UnloadTexture(Texture2D t) {}
static inline void DrawTextureEx(Texture2D t, Vector2 p, float r, float s, Color c) {}
static inline bool IsMusicValid(Music m) {
    (void)m;
    return false;
}
static inline bool IsAudioDeviceReady(void) {
    return false;
}
static inline bool IsWindowReady(void) {
    return true;
}
static inline bool IsWindowFocused(void) {
    return true;
}
static inline bool ChangeDirectory(const char *p) {
    (void)p;
    return true;
}
static inline const char *GetApplicationDirectory(void) {
    return ".";
}
static inline bool FileExists(const char *p) {
    (void)p;
    return true;
}
static inline float GetFrameTime(void) {
    return 1.0f / 60;
}
static inline void SetExitKey(int key) {
    (void)key;
}
static inline void ClearBackground(Color color) {
    (void)color;
}
static inline void DrawCircle(int x, int y, float radius, Color color) {
    (void)x;
    (void)y;
    (void)radius;
    (void)color;
}
static inline void DrawCircleLines(int x, int y, float radius, Color color) {
    (void)x;
    (void)y;
    (void)radius;
    (void)color;
}
static inline Sound LoadSoundFromWave(Wave wave) {
    (void)wave;
    return (Sound){0};
}
static inline bool IsSoundValid(Sound sound) {
    (void)sound;
    return false;
}
static inline bool IsSoundPlaying(Sound sound) {
    (void)sound;
    return false;
}
static inline void PlaySound(Sound sound) {
    (void)sound;
}
static inline void SetSoundVolume(Sound sound, float volume) {
    (void)sound;
    (void)volume;
}
static inline void UnloadSound(Sound sound) {
    (void)sound;
}
static inline void BeginScissorMode(int x, int y, int width, int height) {
    (void)x;
    (void)y;
    (void)width;
    (void)height;
}
static inline void EndScissorMode(void) {}
#endif
