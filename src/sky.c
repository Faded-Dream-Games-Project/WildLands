#include "sky.h"

#include <math.h>
#include <string.h>

#include "rlgl.h"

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
    /* Day spans time01 0.0..0.5 (dawn to dusk); night 0.5..1. */
    float t = sky->time01;
    if (t < 0.5f) {
        /* ramp up 0..0.25 then down 0.25..0.5 */
        if (t < 0.25f) return t / 0.25f;
        return 1.0f - (t - 0.25f) / 0.25f;
    }
    return 0.0f;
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

/* Sun/moon direction on a great circle: east at dawn, overhead at noon,
 * west at dusk, below the horizon at night. */
static void celestial_dir(float t, float *x, float *y, float *z) {
    float ang = t * 2.0f * PI - PI * 0.5f;
    *x = cosf(ang);
    *y = sinf(ang);
    *z = 0.15f;
}

void sky_draw(const Sky *sky) {
    int w = GetScreenWidth();
    int h = GetScreenHeight();
    float daylight = sky_daylight(sky);

    /* Stars fade in at night. */
    if (daylight < 0.35f) {
        float star_alpha = (0.35f - daylight) / 0.35f;
        unsigned char a = (unsigned char)(210.0f * star_alpha);
        /* Deterministic pseudo-random star field. */
        for (int i = 0; i < 90; i++) {
            unsigned int hx = (unsigned int)i * 2654435761u;
            hx ^= hx >> 13;
            float sx = (float)((hx >> 8) & 1023) / 1023.0f * (float)w;
            float sy = (float)((hx >> 18) & 511) / 511.0f * (float)h * 0.7f;
            int tw = 1 + (int)((hx >> 4) & 1);
            DrawRectangle((int)sx, (int)sy, tw, tw, (Color){ 220, 228, 255, a });
        }
    }

    /* Sun and moon: large glowing discs positioned on the celestial circle. */
    float cx = (float)w * 0.5f;
    float cy = (float)h * 0.5f;
    float radius = (float)(w < h ? w : h) * 0.65f;

    float sx, sy, sz;
    celestial_dir(sky->time01, &sx, &sy, &sz);
    if (sy > -0.2f) {
        float px = cx + sx * radius * 0.6f;
        float py = cy - sy * radius * 0.75f;
        int sun_r = 34;
        for (int r = sun_r + 22; r > sun_r; r -= 4) {
            float k = (float)(sun_r + 22 - r) / 22.0f;
            Color glow = { 255, 240, 190, (unsigned char)(70.0f * (1.0f - k)) };
            DrawCircle((int)px, (int)py, (float)r, glow);
        }
        DrawCircle((int)px, (int)py, (float)sun_r, (Color){ 255, 246, 210, 255 });
    }

    /* Moon travels the opposite arc. Phase cycles over 8 in-game days. */
    float mx, my, mz;
    celestial_dir(sky->time01 < 0.5f ? sky->time01 + 0.5f : sky->time01 - 0.5f, &mx, &my, &mz);
    if (my > -0.2f) {
        float px = cx + mx * radius * 0.6f;
        float py = cy - my * radius * 0.75f;
        DrawCircle((int)px, (int)py, 26.0f, (Color){ 226, 232, 240, 245 });
        /* Craters. */
        DrawCircle((int)px + 8, (int)py - 4, 5.0f, (Color){ 190, 198, 210, 255 });
        DrawCircle((int)px - 6, (int)py + 7, 4.0f, (Color){ 196, 204, 216, 255 });
        DrawCircle((int)px - 2, (int)py - 8, 3.0f, (Color){ 186, 194, 208, 255 });

        /* Phase: a dark disc offset along the travel direction covers part of
         * the moon; the offset sweeps across as days pass. */
        float day_index = sky_day_index(sky);
        float phase = fmodf(day_index, 8.0f) / 8.0f;         /* 0..1 */
        float off = (phase - 0.5f) * 2.0f * 52.0f;            /* -52..52 px */
        Color shade = sky_color_top(sky);
        DrawCircle((int)(px + off), (int)py, 27.0f,
                   (Color){ shade.r, shade.g, shade.b, 235 });
    }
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
    if (!sky->clouds_on) return;

    float day = sky_daylight(sky);
    Color cloud = lerp_color((Color){ 62, 74, 104, 255 },
                             (Color){ 244, 248, 255, 255 }, day);
    cloud = lerp_color(cloud, sky_color_horizon(sky), (1.0f - day) * 0.35f);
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
            float cy = CLOUD_BASE_Y - sky->origin.y * 16 + (float)((h >> 4) & 0x7u) * 0.45f;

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
