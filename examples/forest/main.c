#include <night.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#define FOREST_ROWS 8
#define TREE_COLUMNS_PER_SIDE 4
#define TREE_COUNT (FOREST_ROWS * TREE_COLUMNS_PER_SIDE * 2)
#define FOREST_ROCK_COUNT 48
#define PI_F 3.14159265358979323846f

typedef struct ForestTree {
    float x;
    float z;
    float height;
    float crown_scale;
} ForestTree;

typedef struct MeshBuilder {
    NightVec3* vertices;
    size_t count;
    size_t capacity;
    bool failed;
} MeshBuilder;

typedef struct ForestGame {
    ForestTree trees[TREE_COUNT];
    float player_x;
    float player_z;
    float yaw;
    float step_timer;
    float ambience_timer;
    float message_timer;
    int32_t rumble_gamepad;
    bool pbr_enabled;
    char message[96];
    NightModel* terrain;
    NightModel* trail;
    NightModel* trunk;
    NightModel* canopy;
    NightModel* rock;
    NightModel* undergrowth;
} ForestGame;

static ForestGame g_game;

static bool mesh_push(MeshBuilder* mesh, NightVec3 vertex) {
    if (mesh->failed) return false;
    if (mesh->count == mesh->capacity) {
        size_t next = mesh->capacity ? mesh->capacity * 2 : 256;
        if (next < mesh->capacity || next > SIZE_MAX / sizeof(*mesh->vertices)) {
            mesh->failed = true;
            return false;
        }
        NightVec3* vertices = (NightVec3*)realloc(mesh->vertices,
                                                   next * sizeof(*vertices));
        if (!vertices) {
            mesh->failed = true;
            return false;
        }
        mesh->vertices = vertices;
        mesh->capacity = next;
    }
    mesh->vertices[mesh->count++] = vertex;
    return true;
}

static void mesh_triangle(MeshBuilder* mesh, NightVec3 a, NightVec3 b, NightVec3 c) {
    NightVec3 area = night_vec3_cross(night_vec3_sub(b, a), night_vec3_sub(c, a));
    if (!isfinite(area.x) || !isfinite(area.y) || !isfinite(area.z) ||
        night_vec3_len(area) < 1.0e-6f) {
        return;
    }
    mesh_push(mesh, a);
    mesh_push(mesh, b);
    mesh_push(mesh, c);
}

static NightModel* mesh_finish(MeshBuilder* mesh) {
    NightModel* model = NULL;
    if (!mesh->failed && mesh->count >= 3) {
        model = night_model_create(mesh->vertices, mesh->count);
    }
    free(mesh->vertices);
    mesh->vertices = NULL;
    return model;
}

static float terrain_height(float x, float z) {
    return 0.42f * sinf(x * 0.13f + z * 0.05f) +
           0.30f * cosf(z * 0.11f - x * 0.045f) +
           0.10f * sinf(x * 0.38f + z * 0.27f);
}

static float trail_center(float z) {
    return 1.15f * sinf(z * 0.095f) + 0.35f * sinf(z * 0.21f);
}

static NightVec3 sphere_point(float latitude, float longitude) {
    float ring = cosf(latitude);
    return night_vec3(ring * cosf(longitude), sinf(latitude),
                      ring * sinf(longitude));
}

static NightModel* make_terrain(void) {
    MeshBuilder mesh = {0};
    const int cells = 64;
    const float extent = 54.0f;
    for (int z = 0; z < cells; ++z) {
        for (int x = 0; x < cells; ++x) {
            float x0 = -extent + 2.0f * extent * (float)x / (float)cells;
            float x1 = -extent + 2.0f * extent * (float)(x + 1) / (float)cells;
            float z0 = -extent + 2.0f * extent * (float)z / (float)cells;
            float z1 = -extent + 2.0f * extent * (float)(z + 1) / (float)cells;
            NightVec3 a = night_vec3(x0, terrain_height(x0, z0), z0);
            NightVec3 b = night_vec3(x1, terrain_height(x1, z0), z0);
            NightVec3 c = night_vec3(x1, terrain_height(x1, z1), z1);
            NightVec3 d = night_vec3(x0, terrain_height(x0, z1), z1);
            mesh_triangle(&mesh, a, d, c);
            mesh_triangle(&mesh, a, c, b);
        }
    }
    return mesh_finish(&mesh);
}

static NightModel* make_trail(void) {
    MeshBuilder mesh = {0};
    const int segments = 120;
    const float width = 2.2f;
    for (int i = 0; i < segments; ++i) {
        float z0 = 36.0f - 72.0f * (float)i / (float)segments;
        float z1 = 36.0f - 72.0f * (float)(i + 1) / (float)segments;
        float center0 = trail_center(z0);
        float center1 = trail_center(z1);
        NightVec3 a = night_vec3(center0 - width, terrain_height(center0 - width, z0) + 0.035f, z0);
        NightVec3 b = night_vec3(center0 + width, terrain_height(center0 + width, z0) + 0.035f, z0);
        NightVec3 c = night_vec3(center1 + width, terrain_height(center1 + width, z1) + 0.035f, z1);
        NightVec3 d = night_vec3(center1 - width, terrain_height(center1 - width, z1) + 0.035f, z1);
        mesh_triangle(&mesh, a, b, c);
        mesh_triangle(&mesh, a, c, d);
    }
    return mesh_finish(&mesh);
}

static NightModel* make_trunk(void) {
    MeshBuilder mesh = {0};
    const int sides = 14;
    const float heights[] = {0.0f, 0.18f, 0.42f, 0.68f, 1.0f};
    const float radii[] = {0.60f, 0.45f, 0.37f, 0.30f, 0.22f};
    for (int level = 0; level < 4; ++level) {
        for (int i = 0; i < sides; ++i) {
            float a0 = 2.0f * PI_F * (float)i / (float)sides;
            float a1 = 2.0f * PI_F * (float)(i + 1) / (float)sides;
            float r0 = radii[level] * (1.0f + 0.035f * sinf(a0 * 3.0f + (float)level));
            float r1 = radii[level] * (1.0f + 0.035f * sinf(a1 * 3.0f + (float)level));
            float r2 = radii[level + 1] *
                       (1.0f + 0.035f * sinf(a1 * 3.0f + (float)(level + 1)));
            float r3 = radii[level + 1] *
                       (1.0f + 0.035f * sinf(a0 * 3.0f + (float)(level + 1)));
            NightVec3 b0 = night_vec3(r0 * cosf(a0), heights[level], r0 * sinf(a0));
            NightVec3 b1 = night_vec3(r1 * cosf(a1), heights[level], r1 * sinf(a1));
            NightVec3 t0 = night_vec3(r3 * cosf(a0), heights[level + 1],
                                      r3 * sinf(a0));
            NightVec3 t1 = night_vec3(r2 * cosf(a1), heights[level + 1],
                                      r2 * sinf(a1));
            mesh_triangle(&mesh, b0, t0, t1);
            mesh_triangle(&mesh, b0, t1, b1);
        }
    }
    return mesh_finish(&mesh);
}

static NightModel* make_canopy(void) {
    MeshBuilder mesh = {0};
    const int sides = 12;
    const int stacks = 8;
    for (int stack = 0; stack < stacks; ++stack) {
        float lat0 = -0.5f * PI_F + PI_F * (float)stack / (float)stacks;
        float lat1 = -0.5f * PI_F + PI_F * (float)(stack + 1) / (float)stacks;
        for (int side = 0; side < sides; ++side) {
            float lon0 = 2.0f * PI_F * (float)side / (float)sides;
            float lon1 = 2.0f * PI_F * (float)(side + 1) / (float)sides;
            NightVec3 a = sphere_point(lat0, lon0);
            NightVec3 b = sphere_point(lat1, lon0);
            NightVec3 c = sphere_point(lat1, lon1);
            NightVec3 d = sphere_point(lat0, lon1);
            mesh_triangle(&mesh, a, b, c);
            mesh_triangle(&mesh, a, c, d);
        }
    }
    return mesh_finish(&mesh);
}

static NightModel* make_rock(void) {
    MeshBuilder mesh = {0};
    const int sides = 10;
    const int stacks = 6;
    for (int stack = 0; stack < stacks; ++stack) {
        float lat0 = -0.5f * PI_F + PI_F * (float)stack / (float)stacks;
        float lat1 = -0.5f * PI_F + PI_F * (float)(stack + 1) / (float)stacks;
        for (int side = 0; side < sides; ++side) {
            float lon0 = 2.0f * PI_F * (float)side / (float)sides;
            float lon1 = 2.0f * PI_F * (float)(side + 1) / (float)sides;
            NightVec3 points[4] = {
                sphere_point(lat0, lon0), sphere_point(lat1, lon0),
                sphere_point(lat1, lon1), sphere_point(lat0, lon1)
            };
            for (int i = 0; i < 4; ++i) {
                float distortion = 1.0f + 0.11f * sinf(points[i].x * 7.0f + points[i].z * 4.0f) +
                                   0.06f * cosf(points[i].z * 9.0f - points[i].y * 5.0f);
                points[i].x *= distortion;
                points[i].y *= distortion * 0.72f;
                points[i].z *= distortion;
            }
            mesh_triangle(&mesh, points[0], points[1], points[2]);
            mesh_triangle(&mesh, points[0], points[2], points[3]);
        }
    }
    return mesh_finish(&mesh);
}

static NightModel* make_undergrowth(void) {
    MeshBuilder mesh = {0};
    unsigned int random = 0xC0FFEEu;
    for (int patch = 0; patch < 3000; ++patch) {
        random = random * 1664525u + 1013904223u;
        float x = ((float)(random >> 8) / 16777216.0f - 0.5f) * 70.0f;
        random = random * 1664525u + 1013904223u;
        float z = ((float)(random >> 8) / 16777216.0f - 0.5f) * 70.0f;
        if (fabsf(x - trail_center(z)) < 3.0f) continue;
        bool near_tree = false;
        for (size_t i = 0; i < TREE_COUNT; ++i) {
            float dx = x - g_game.trees[i].x;
            float dz = z - g_game.trees[i].z;
            if (dx * dx + dz * dz < 1.8f * 1.8f) {
                near_tree = true;
                break;
            }
        }
        if (near_tree) continue;
        float ground = terrain_height(x, z) + 0.04f;
        for (int blade = 0; blade < 6; ++blade) {
            random = random * 1664525u + 1013904223u;
            float angle = 2.0f * PI_F * (float)(random >> 8) / 16777216.0f;
            float height = 0.32f + (float)(random & 255u) / 560.0f;
            float spread = 0.10f + (float)((random >> 8) & 127u) / 1400.0f;
            NightVec3 root = night_vec3(x, ground, z);
            NightVec3 tip = night_vec3(x + cosf(angle) * height * 0.35f,
                                       ground + height,
                                       z + sinf(angle) * height * 0.35f);
            NightVec3 side = night_vec3(-sinf(angle) * spread, 0.0f,
                                        cosf(angle) * spread);
            NightVec3 root_left = night_vec3_add(root, night_vec3_scale(side, 0.5f));
            NightVec3 root_right = night_vec3_sub(root, night_vec3_scale(side, 0.5f));
            NightVec3 tip_left = night_vec3_add(tip, night_vec3_scale(side, 0.06f));
            NightVec3 tip_right = night_vec3_sub(tip, night_vec3_scale(side, 0.06f));
            mesh_triangle(&mesh, root_left, tip_left, tip_right);
            mesh_triangle(&mesh, root_left, tip_right, root_right);
        }
    }
    return mesh_finish(&mesh);
}

static void destroy_meshes(void) {
    night_model_destroy(g_game.terrain);
    night_model_destroy(g_game.trail);
    night_model_destroy(g_game.trunk);
    night_model_destroy(g_game.canopy);
    night_model_destroy(g_game.rock);
    night_model_destroy(g_game.undergrowth);
    g_game.terrain = NULL;
    g_game.trail = NULL;
    g_game.trunk = NULL;
    g_game.canopy = NULL;
    g_game.rock = NULL;
    g_game.undergrowth = NULL;
}

static bool create_meshes(void) {
    g_game.terrain = make_terrain();
    g_game.trail = make_trail();
    g_game.trunk = make_trunk();
    g_game.canopy = make_canopy();
    g_game.rock = make_rock();
    g_game.undergrowth = make_undergrowth();
    if (g_game.terrain && g_game.trail && g_game.trunk && g_game.canopy &&
        g_game.rock && g_game.undergrowth) {
        return true;
    }
    fprintf(stderr, "[Nightfall Woods] Could not create procedural forest meshes; using the basic renderer.\n");
    destroy_meshes();
    return false;
}

static void show_message(const char* message, float duration) {
    snprintf(g_game.message, sizeof(g_game.message), "%s", message);
    g_game.message_timer = duration;
}

static float tree_distance_squared(float x, float z, const ForestTree* tree) {
    float dx = x - tree->x;
    float dz = z - tree->z;
    return dx * dx + dz * dz;
}

static bool forest_position_blocked(float x, float z) {
    for (size_t i = 0; i < TREE_COUNT; ++i) {
        if (tree_distance_squared(x, z, &g_game.trees[i]) < 0.78f * 0.78f) {
            return true;
        }
    }
    return fabsf(x) > 48.0f || fabsf(z) > 48.0f;
}

static void forest_init(void* user_data) {
    (void)user_data;
    size_t index = 0;
    for (int32_t row = 0; row < FOREST_ROWS; ++row) {
        for (int32_t side = -1; side <= 1; side += 2) {
            for (int32_t column = 0; column < TREE_COLUMNS_PER_SIDE; ++column) {
                ForestTree* tree = &g_game.trees[index++];
                tree->x = (float)side * (5.0f + (float)column * 4.4f);
                tree->x += sinf((float)(row * 17 + column * 11 + side)) * 0.65f;
                tree->z = 28.0f - (float)row * 8.0f +
                          cosf((float)(row * 13 + column * 7)) * 1.0f;
                tree->height = 5.2f + (float)((row * 7 + column * 3) % 6) * 0.42f;
                tree->crown_scale = 1.0f + (float)((row + column * 3) % 4) * 0.08f;
            }
        }
    }
    g_game.player_z = 19.0f;
    g_game.rumble_gamepad = -1;
    g_game.pbr_enabled = night_get_backend() == NIGHT_BACKEND_DX11 && create_meshes();

    NightDirectionalLight sunlight = {
        {-0.42f, -0.84f, -0.34f}, {255, 218, 172, 255}, 3.2f
    };
    night_app_set_directional_light(sunlight);
    night_app_set_fog(night_rgba(151, 181, 193, 255), 24.0f, 70.0f);

    NightAudioEventDesc wind = {
        "forest_wind", NIGHT_WAVE_NOISE, 90.0f, 1.4f, 0.08f, 0.1f,
        false, 1.0f, 20.0f
    };
    NightAudioEventDesc footsteps = {
        "forest_step", NIGHT_WAVE_NOISE, 72.0f, 0.07f, 0.12f, 0.03f,
        false, 1.0f, 12.0f
    };
    night_audio_register_event(&wind);
    night_audio_register_event(&footsteps);
    night_audio_trigger("forest_wind");
    show_message("WASD move  |  arrows look", 6.0f);
}

static void forest_update(float dt, void* user_data) {
    (void)user_data;
    float turn = 0.0f;
    float forward = 0.0f;
    float strafe = 0.0f;
    if (night_key_down(NIGHT_KEY_LEFT)) turn -= 1.0f;
    if (night_key_down(NIGHT_KEY_RIGHT)) turn += 1.0f;
    if (night_key_down(NIGHT_KEY_W) || night_key_down(NIGHT_KEY_UP)) forward += 1.0f;
    if (night_key_down(NIGHT_KEY_S) || night_key_down(NIGHT_KEY_DOWN)) forward -= 1.0f;
    if (night_key_down(NIGHT_KEY_D)) strafe += 1.0f;
    if (night_key_down(NIGHT_KEY_A)) strafe -= 1.0f;

    for (int32_t pad = 0; pad < NIGHT_MAX_GAMEPADS; ++pad) {
        if (!night_gamepad_connected(pad)) continue;
        strafe += night_gamepad_axis(pad, NIGHT_GAMEPAD_AXIS_LEFT_X);
        forward -= night_gamepad_axis(pad, NIGHT_GAMEPAD_AXIS_LEFT_Y);
        turn += night_gamepad_axis(pad, NIGHT_GAMEPAD_AXIS_RIGHT_X);
    }
    if (turn < -1.0f) turn = -1.0f;
    if (turn > 1.0f) turn = 1.0f;
    if (forward < -1.0f) forward = -1.0f;
    if (forward > 1.0f) forward = 1.0f;
    if (strafe < -1.0f) strafe = -1.0f;
    if (strafe > 1.0f) strafe = 1.0f;

    g_game.yaw += turn * dt * 1.8f;
    float forward_x = sinf(g_game.yaw);
    float forward_z = -cosf(g_game.yaw);
    float move_x = (forward_x * forward + cosf(g_game.yaw) * strafe) * dt * 4.0f;
    float move_z = (forward_z * forward - sinf(g_game.yaw) * strafe) * dt * 4.0f;
    bool moved = fabsf(move_x) + fabsf(move_z) > 0.001f;
    bool blocked = forest_position_blocked(g_game.player_x + move_x, g_game.player_z + move_z);
    if (moved && !blocked) {
        g_game.player_x += move_x;
        g_game.player_z += move_z;
        g_game.step_timer -= dt;
        if (g_game.step_timer <= 0.0f) {
            night_audio_trigger_at("forest_step",
                                   night_vec3(g_game.player_x,
                                              terrain_height(g_game.player_x, g_game.player_z),
                                              g_game.player_z));
            g_game.step_timer = 0.42f;
        }
        g_game.rumble_gamepad = -1;
    } else if (moved && blocked && g_game.rumble_gamepad < 0) {
        for (int32_t pad = 0; pad < NIGHT_MAX_GAMEPADS; ++pad) {
            if (night_gamepad_connected(pad) &&
                night_gamepad_rumble(pad, 0.25f, 0.65f, 0.12f)) {
                g_game.rumble_gamepad = pad;
                break;
            }
        }
        show_message("The trees keep the forest path.", 2.0f);
    }

    g_game.ambience_timer -= dt;
    if (g_game.ambience_timer <= 0.0f) {
        night_audio_trigger("forest_wind");
        g_game.ambience_timer = 4.5f;
    }
    if (g_game.message_timer > 0.0f) {
        g_game.message_timer -= dt;
    }
}

static NightPBRMaterial pbr_material(NightColor color, float roughness, float ao) {
    NightPBRMaterial material = {color, 0.0f, roughness, ao};
    return material;
}

static void draw_pbr_tree(const ForestTree* tree) {
    float ground = terrain_height(tree->x, tree->z);
    float tree_yaw = sinf(tree->x * 1.17f + tree->z * 0.43f) * PI_F;
    night_app_draw_model_pbr(g_game.trunk, night_vec3(tree->x, ground, tree->z),
                             night_vec3(0, 0, 0),
                             night_vec3(0.62f, tree->height, 0.62f),
                             pbr_material(night_rgba(88, 59, 39, 255), 0.9f, 0.85f));
    const NightVec3 root_rotations[4] = {
        {-1.18f, 0.0f, 0.0f}, {1.18f, 0.0f, 0.0f},
        {0.0f, 0.0f, -1.18f}, {0.0f, 0.0f, 1.18f}
    };
    for (int i = 0; i < 4; ++i) {
        night_app_draw_model_pbr(
            g_game.trunk, night_vec3(tree->x, ground - 0.04f, tree->z),
            night_vec3(root_rotations[i].x, tree_yaw, root_rotations[i].z),
            night_vec3(0.28f, 0.9f, 0.28f),
            pbr_material(night_rgba(88, 59, 39, 255), 0.93f, 0.82f));
    }
    const NightVec3 branch_positions[3] = {
        {-0.12f, 0.36f, 0.0f}, {0.10f, 0.50f, 0.0f}, {-0.08f, 0.63f, 0.0f}
    };
    const NightVec3 branch_rotations[3] = {
        {0.0f, 0.45f, -0.85f}, {0.15f, -0.55f, 0.78f}, {-0.2f, 2.2f, -0.68f}
    };
    for (int i = 0; i < 3; ++i) {
        night_app_draw_model_pbr(
            g_game.trunk,
            night_vec3(tree->x + branch_positions[i].x,
                       ground + tree->height * branch_positions[i].y,
                       tree->z + branch_positions[i].z),
            night_vec3(branch_rotations[i].x, tree_yaw + branch_rotations[i].y,
                       branch_rotations[i].z),
            night_vec3(0.24f, 1.5f - (float)i * 0.15f, 0.24f),
            pbr_material(night_rgba(88, 59, 39, 255), 0.92f, 0.82f));
    }
    float crown_y = ground + tree->height * 0.72f;
    const float offsets[5][3] = {
        {-0.62f, 0.0f, 0.12f}, {0.54f, 0.10f, -0.28f},
        {-0.40f, 0.48f, 0.48f}, {0.46f, 0.54f, 0.38f},
        {0.0f, 0.82f, 0.0f}
    };
    const NightColor leaves[5] = {
        {37, 78, 45, 255}, {45, 91, 50, 255}, {42, 87, 47, 255},
        {53, 101, 55, 255}, {65, 117, 61, 255}
    };
    for (int i = 0; i < 5; ++i) {
        float crown_radius = (i == 4 ? 1.22f : (i < 2 ? 1.42f : 1.16f)) *
                             tree->crown_scale;
        float offset_x = offsets[i][0] * cosf(tree_yaw) + offsets[i][2] * sinf(tree_yaw);
        float offset_z = -offsets[i][0] * sinf(tree_yaw) + offsets[i][2] * cosf(tree_yaw);
        night_app_draw_model_pbr(
            g_game.canopy,
            night_vec3(tree->x + offset_x, crown_y + offsets[i][1],
                       tree->z + offset_z),
            night_vec3(0, 0, 0),
            night_vec3(crown_radius, crown_radius * 0.82f, crown_radius),
            pbr_material(leaves[i], 0.88f, 0.9f));
    }
}

static void draw_pbr_rocks(void) {
    unsigned int random = 0x51A7u;
    for (int i = 0; i < FOREST_ROCK_COUNT; ++i) {
        random = random * 1664525u + 1013904223u;
        float x = ((float)(random >> 8) / 16777216.0f - 0.5f) * 62.0f;
        random = random * 1664525u + 1013904223u;
        float z = ((float)(random >> 8) / 16777216.0f - 0.5f) * 62.0f;
        if (fabsf(x - trail_center(z)) < 3.2f) continue;
        random = random * 1664525u + 1013904223u;
        float radius = 0.22f + (float)(random & 255u) / 900.0f;
        float y = terrain_height(x, z) + radius * 0.35f;
        night_app_draw_model_pbr(
            g_game.rock, night_vec3(x, y, z),
            night_vec3((float)(random & 7u) * 0.12f, (float)(random & 31u) * 0.2f, 0.1f),
            night_vec3(radius * 1.4f, radius * 0.7f, radius),
            pbr_material(night_rgba(92, 96, 91, 255), 0.82f, 0.8f));
    }
}

static void draw_fallback_forest(void) {
    night_app_draw_cube(night_vec3(0, -0.1f, 0), night_vec3(0, 0, 0),
                        night_vec3(108, 0.2f, 108), night_rgba(57, 91, 55, 255));
    for (size_t i = 0; i < TREE_COUNT; ++i) {
        const ForestTree* tree = &g_game.trees[i];
        night_app_draw_cube(night_vec3(tree->x, tree->height * 0.36f, tree->z),
                            night_vec3(0, 0, 0),
                            night_vec3(0.52f, tree->height * 0.72f, 0.52f),
                            night_rgba(99, 65, 42, 255));
        night_app_draw_cube(night_vec3(tree->x, tree->height * 0.79f, tree->z),
                            night_vec3(0, 0, 0), night_vec3(2.4f, 1.5f, 2.4f),
                            night_rgba(48, 105, 61, 255));
        night_app_draw_cube(night_vec3(tree->x, tree->height * 0.99f, tree->z),
                            night_vec3(0, 0, 0), night_vec3(1.65f, 1.25f, 1.65f),
                            night_rgba(62, 132, 72, 255));
    }
}

static void forest_render(void* user_data) {
    (void)user_data;
    float ground = terrain_height(g_game.player_x, g_game.player_z);
    NightVec3 eye = night_vec3(g_game.player_x, ground + 1.72f, g_game.player_z);
    NightVec3 look = night_vec3(g_game.player_x + sinf(g_game.yaw),
                                ground + 1.60f,
                                g_game.player_z - cosf(g_game.yaw));
    night_app_set_camera(eye, look, 68.0f);
    night_app_clear(night_rgba(151, 181, 193, 255));

    if (g_game.pbr_enabled) {
        night_app_draw_model_pbr(g_game.terrain, night_vec3(0, 0, 0),
                                 night_vec3(0, 0, 0), night_vec3(1, 1, 1),
                                 pbr_material(night_rgba(73, 91, 61, 255), 0.96f, 0.86f));
        night_app_draw_model_pbr(g_game.trail, night_vec3(0, 0, 0),
                                 night_vec3(0, 0, 0), night_vec3(1, 1, 1),
                                 pbr_material(night_rgba(91, 70, 51, 255), 0.98f, 0.78f));
        for (size_t i = 0; i < TREE_COUNT; ++i) draw_pbr_tree(&g_game.trees[i]);
        night_app_draw_model_pbr(g_game.undergrowth, night_vec3(0, 0, 0),
                                 night_vec3(0, 0, 0), night_vec3(1, 1, 1),
                                 pbr_material(night_rgba(58, 91, 45, 255), 0.9f, 0.82f));
        draw_pbr_rocks();
    } else {
        draw_fallback_forest();
    }

    float center_x = (float)night_get_width() * 0.5f;
    float center_y = (float)night_get_height() * 0.5f;
    NightColor reticle = night_rgba(238, 242, 219, 230);
    night_app_draw_rect_2d((NightRect){center_x - 8.0f, center_y - 1.0f, 6.0f, 2.0f}, reticle);
    night_app_draw_rect_2d((NightRect){center_x + 2.0f, center_y - 1.0f, 6.0f, 2.0f}, reticle);
    night_app_draw_rect_2d((NightRect){center_x - 1.0f, center_y - 8.0f, 2.0f, 6.0f}, reticle);
    night_app_draw_rect_2d((NightRect){center_x - 1.0f, center_y + 2.0f, 2.0f, 6.0f}, reticle);

    night_ui_label(20.0f, 18.0f, "NIGHTFALL WOODS", 1.5f,
                   night_rgba(242, 235, 206, 255));
    night_ui_label(20.0f, 44.0f, "Left stick/WASD move  |  Right stick/arrows look",
                   1.0f, night_rgba(226, 232, 214, 255));
    night_ui_label(20.0f, 64.0f, "Explore the forest  |  Press into a tree for controller haptics",
                   1.0f, night_rgba(226, 232, 214, 255));
    if (g_game.message_timer > 0.0f) {
        night_ui_label(20.0f, (float)night_get_height() - 34.0f,
                       g_game.message, 1.0f, night_rgba(255, 227, 153, 255));
    }
}

static void forest_shutdown(void* user_data) {
    (void)user_data;
    destroy_meshes();
}

int main(void) {
    NightConfig config = night_default_config();
    config.title = "Nightfall Woods";
    config.enable_ray_traced_shadows = false;
    config.antialiasing = NIGHT_ANTIALIASING_FXAA;
    config.rain_intensity = 0.0f;

    NightGameCallbacks callbacks = {0};
    callbacks.on_init = forest_init;
    callbacks.on_update = forest_update;
    callbacks.on_render = forest_render;
    callbacks.on_shutdown = forest_shutdown;
    return night_run_game(&config, &callbacks);
}
