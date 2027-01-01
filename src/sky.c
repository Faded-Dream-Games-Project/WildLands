#include "sky.h"
#include "mods.h"

#include <math.h>
#include <string.h>

#include "rlgl.h"
#include "raymath.h"
#include "ecology.h"

/* Cloud grid: clouds are anchored in world space and wrap seamlessly around
 * the player. The hash repeats after CLOUD_NX x CLOUD_NZ cells, which matches
 * the scroll periods so the wrap at cloud_offset 1 -> 0 is invisible. */
#define CLOUD_CELL 64.0f
#define CLOUD_GRID 7
#define CLOUD_NX 16
#define CLOUD_NZ 13
#define CLOUD_PERIOD_X (CLOUD_CELL * (float)CLOUD_NX)
#define CLOUD_PERIOD_Z (CLOUD_CELL * (float)CLOUD_NZ)
#define CLOUD_BASE_Y 76.0f
/* Cells entering the grid edge are at least CLOUD_GRID cells away, so fading
 * them out before that distance hides any pop when the player moves. */
#define CLOUD_FADE_START 240.0f
#define CLOUD_FADE_END 448.0f

/* Keyframe colors across the day: dawn, noon, dusk, night. */
static const Color DAWN_TOP = { 46, 90, 150, 255 };
static const Color DAWN_HORIZON = { 250, 190, 140, 255 };
static const Color NOON_TOP = { 70, 134, 222, 255 };
static const Color NOON_HORIZON = { 170, 210, 242, 255 };
static const Color DUSK_TOP = { 52, 44, 110, 255 };
static const Color DUSK_HORIZON = { 240, 140, 90, 255 };
static const Color NIGHT_TOP = { 8, 12, 30, 255 };
static const Color NIGHT_HORIZON = { 24, 30, 60, 255 };

static Color lerp_color(Color a, Color b, float t) {
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    Color out;
    out.r = (unsigned char)((float)a.r + ((float)b.r - (float)a.r) * t);
    out.g = (unsigned char)((float)a.g + ((float)b.g - (float)a.g) * t);
    out.b = (unsigned char)((float)a.b + ((float)b.b - (float)a.b) * t);
    out.a = (unsigned char)((float)a.a + ((float)b.a - (float)a.a) * t);
    return out;
}

void sky_init(Sky *sky, float day_length_seconds) {
    memset(sky, 0, sizeof(*sky));
    sky->time01 = 0.22f;               /* just before noon: bright first impression */
    sky->day_length = day_length_seconds > 0.0f ? day_length_seconds : 600.0f;
    sky->clouds_on = true;
}

void sky_set_day_length(Sky *sky, float seconds) {
    if (seconds >= 60.0f) sky->day_length = seconds;
}

void sky_update(Sky *sky, float dt, float px, float pz, bool clouds_on) {
    sky->seconds += dt;
    sky->time01 += dt / sky->day_length;
    if (sky->time01 >= 1.0f) {
        sky->time01 -= 1.0f;
        sky->day_count += 1.0f;
    }
    sky->clouds_on = clouds_on;
    sky->cloud_offset += dt * 0.0025f;
    if (sky->cloud_offset > 1.0f) sky->cloud_offset -= 1.0f;
    sky->cloud_x = px;
    sky->cloud_z = pz;
}

float sky_day_index(const Sky *sky) {
    return sky->day_count + sky->time01;
}

/* How much sun is up: 0 at night, 1 at noon. */
float sky_daylight(const Sky *sky) {
    float elevation = sinf(sky->time01 * 2 * PI);
    float day = Clamp((elevation + .15f) * 1.32f, 0, 1);
    float eclipse = Clamp((fabsf(fmodf(sky_day_index(sky), 24) - 12.25f) - .006f) / .039f, 0, 1);
    return day * (.07f + .93f * eclipse * eclipse * (3 - 2 * eclipse));
}

static void sky_blend(const Sky *sky, Color *top, Color *horizon) {
    float t = sky->time01;
    if (t < 0.25f) {          /* dawn -> noon */
        float k = t / 0.25f;
        *top = lerp_color(DAWN_TOP, NOON_TOP, k);
        *horizon = lerp_color(DAWN_HORIZON, NOON_HORIZON, k);
    } else if (t < 0.5f) {    /* noon -> dusk */
        float k = (t - 0.25f) / 0.25f;
        *top = lerp_color(NOON_TOP, DUSK_TOP, k);
        *horizon = lerp_color(NOON_HORIZON, DUSK_HORIZON, k);
    } else if (t < 0.6f) {   /* dusk -> night */
        float k = (t - 0.5f) / 0.1f;
        *top = lerp_color(DUSK_TOP, NIGHT_TOP, k);
        *horizon = lerp_color(DUSK_HORIZON, NIGHT_HORIZON, k);
    } else if (t < 0.9f) {   /* night */
        *top = NIGHT_TOP;
        *horizon = NIGHT_HORIZON;
    } else {                 /* night -> dawn */
        float k = (t - 0.9f) / 0.1f;
        *top = lerp_color(NIGHT_TOP, DAWN_TOP, k);
        *horizon = lerp_color(NIGHT_HORIZON, DAWN_HORIZON, k);
    }
}

Color sky_color_top(const Sky *sky) {
    Color top, horizon;
    sky_blend(sky, &top, &horizon);
    return top;
}

Color sky_color_horizon(const Sky *sky) {
    Color top, horizon;
    sky_blend(sky, &top, &horizon);
    return horizon;
}

Color sky_fog_color(const Sky *sky) {
    return sky_color_horizon(sky);
}

Vector3 sky_sun_direction(float day) {
    float a = day * 2 * PI;
    return (Vector3){ cosf(a), sinf(a) * .93969262f, -sinf(a) * .34202014f };
}

static Shader sky_shader;
void sky_renderer_init(const char *root) {
    sky_shader = LoadShader(NULL, mods_asset_under(root, "shaders/sky.fs"));
}
void sky_renderer_close(void) {
    UnloadShader(sky_shader);
}

void sky_draw(const Sky *sky, Camera3D camera, int width, int height) {
    Vector3 forward = Vector3Normalize(Vector3Subtract(camera.target, camera.position));
    Vector3 right = Vector3Normalize(Vector3CrossProduct(forward, camera.up));
    float scale = tanf(camera.fovy * DEG2RAD * .5f);
    Vector3 up = Vector3Scale(Vector3CrossProduct(right, forward), scale);
    right = Vector3Scale(right, scale * width / height);
    Vector3 solar = sky_sun_direction(sky->time01);
    Vector4 zenith = ColorNormalize(sky_color_top(sky)), horizon = ColorNormalize(sky_color_horizon(sky));
    Vector4 calendar = { sky->time01, sky_day_index(sky), sky_daylight(sky), sky->seconds };
    Vector4 air = { sky->cloudiness, sky->flash, sky->rainbow, sky->realm };
    Vector2 viewport = { width, height };
    Vector3 cloudEye = { camera.position.x + (sky->origin.x % 256) * 16,
                         camera.position.y + sky->origin.y * 16 - AETHER_BASE,
                         camera.position.z + (sky->origin.z % 256) * 16 };
    if (sky_shader.id == rlGetShaderIdDefault()) {
        DrawRectangleGradientV(0, 0, width, height, sky_color_top(sky), sky_color_horizon(sky));
        return;
    }
#define SKY_VALUE(name, v, type)                                                                             \
    SetShaderValue(sky_shader, GetShaderLocation(sky_shader, name), &v, SHADER_UNIFORM_##type)
    SKY_VALUE("forwardDir", forward, VEC3);
    SKY_VALUE("sideDir", right, VEC3);
    SKY_VALUE("upDir", up, VEC3);
    SKY_VALUE("solar", solar, VEC3);
    SKY_VALUE("zenith", zenith, VEC3);
    SKY_VALUE("horizon", horizon, VEC3);
    SKY_VALUE("viewport", viewport, VEC2);
    SKY_VALUE("cloudEye", cloudEye, VEC3);
    SKY_VALUE("calendar", calendar, VEC4);
    SKY_VALUE("air", air, VEC4);
#undef SKY_VALUE
    BeginShaderMode(sky_shader);
    DrawRectangle(0, 0, width, height, WHITE);
    EndShaderMode();
}

static unsigned int cloud_hash(int x, int z, unsigned int salt) {
    unsigned int h = (unsigned int)x * 374761393u +
                     (unsigned int)z * 668265263u + salt;
    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

static int cloud_mod(int v, int n) {
    int r = v % n;
    return r < 0 ? r + n : r;
}

/* World-space cloud clusters: groups of flattened puffs at cloud altitude,
 * anchored to a hashed grid that follows sky->cloud_x/cloud_z and drifts with
 * sky->cloud_offset. Drawn in 3D so clouds sit behind terrain and mountains
 * instead of being pinned to the screen. */
void sky_draw_clouds(const Sky *sky) {
    if (!sky->clouds_on || sky->realm >= 2) return;

    float day = sky_daylight(sky);
    Color cloud = lerp_color((Color){ 62, 74, 104, 255 },
                             (Color){ 244, 248, 255, 255 }, day);
    cloud = lerp_color(cloud, sky_color_horizon(sky), (1.0f - day) * 0.35f);
    cloud = lerp_color(cloud, (Color){ 64, 69, 87, 255 }, sky->cloudiness);
    cloud.a = (unsigned char)(85.0f + 105.0f * day + 0.5f);

    float scroll_x = sky->cloud_offset * CLOUD_PERIOD_X - (sky->origin.x % 64) * 16;
    float scroll_z = -sky->cloud_offset * CLOUD_PERIOD_Z - (sky->origin.z % 52) * 16;
    int base_i = (int)floorf((sky->cloud_x - scroll_x) / CLOUD_CELL);
    int base_z = (int)floorf((sky->cloud_z - scroll_z) / CLOUD_CELL);

    BeginBlendMode(BLEND_ALPHA);
    rlDisableDepthMask();

    for (int gz = -CLOUD_GRID; gz <= CLOUD_GRID; gz++) {
        for (int gx = -CLOUD_GRID; gx <= CLOUD_GRID; gx++) {
            int iu = base_i + gx;
            int iz = base_z + gz;
            int hx = cloud_mod(iu, CLOUD_NX);
            int hz = cloud_mod(iz, CLOUD_NZ);
            unsigned int h = cloud_hash(hx, hz, 0x9e3779b9u);
            if ((h & 0xFFu) > 95u) continue;   /* ~37% of cells hold a cloud */

            float jx = (float)((h >> 8) & 0xFFu) / 255.0f;
            float jz = (float)((h >> 16) & 0xFFu) / 255.0f;
            float scale = 0.75f + (float)((h >> 24) & 0xFFu) / 255.0f * 0.65f;
            float cx = ((float)iu + 0.18f + 0.64f * jx) * CLOUD_CELL + scroll_x;
            float cz = ((float)iz + 0.18f + 0.64f * jz) * CLOUD_CELL + scroll_z;
            float cy = CLOUD_BASE_Y + (sky->realm == AETHER ? AETHER_BASE : 0) - sky->origin.y * 16 +
                       (float)((h >> 4) & 0x7u) * 0.45f;

            float dx = cx - sky->cloud_x;
            float dz = cz - sky->cloud_z;
            float dist2 = dx * dx + dz * dz;
            if (dist2 >= CLOUD_FADE_END * CLOUD_FADE_END) continue;
            float dist = sqrtf(dist2);
            float fade = (CLOUD_FADE_END - dist) / (CLOUD_FADE_END - CLOUD_FADE_START);
            if (fade > 1.0f) fade = 1.0f;
            if (fade <= 0.0f) continue;
            Color puff_color = cloud;
            puff_color.a = (unsigned char)((float)cloud.a * fade + 0.5f);

            int puffs = 3 + (int)((h >> 1) & 0x3u);
            for (int p = 0; p < puffs; p++) {
                unsigned int ph = cloud_hash(hx * 7 + p * 13 + 1,
                                             hz * 5 - p * 3 + 2,
                                             0x85ebca6bu ^ (h >> 8));
                float t = ((float)p + 0.5f) / (float)puffs - 0.5f;
                float ox = t * CLOUD_CELL * 0.52f +
                           ((float)((ph >> 8) & 0xFFu) / 255.0f - 0.5f) * 9.0f;
                float oz = ((float)((ph >> 16) & 0xFFu) / 255.0f - 0.5f) * 16.0f;
                float rx = (8.5f + (float)(ph & 0xFFu) / 255.0f * 6.0f) * scale;
                float rz = (7.0f + (float)((ph >> 24) & 0xFFu) / 255.0f * 5.0f) * scale;
                float ry = (2.6f + (float)((ph >> 4) & 0xFFu) / 255.0f * 1.6f) * scale;
                float py = cy + ((float)((ph >> 12) & 0xFFu) / 255.0f - 0.5f) * 1.5f;

                rlPushMatrix();
                rlTranslatef(cx + ox, py, cz + oz);
                rlScalef(rx, ry, rz);
                DrawSphereEx((Vector3){ 0.0f, 0.0f, 0.0f }, 1.0f, 5, 8, puff_color);
                rlPopMatrix();
            }
        }
    }

    rlEnableDepthMask();
    EndBlendMode();
}
