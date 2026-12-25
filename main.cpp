// CG Term Project - Final Deluxe (No HUD, Global Rain)
//
// Updates:
// 1. Removed Minimap/HUD as requested.
// 2. Rain Effect: Range expanded globally (covers entire map), spawn height increased.
//    - Density increased to match the larger area.
//
// Retained Features:
// - Headlight (Volumetric), Collision, Day/Night Cycle, Stars, Medieval Architecture.
// - Contralateral Gait, Correct HNY Orientation (Face -Y).
//
// Controls:
// - Arrow Keys: Move & Turn
// - Mouse Left Drag: Orbit Camera
// - Mouse Wheel: Zoom
// - Right Click: Menu -> BONUS FEATURES

#include <cmath>
#include <cstdlib>
#include <vector>
#include <deque>
#include <algorithm>
#include <GL/freeglut.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

// --- Math Helpers ---
template <typename T> static T clampT(T v, T lo, T hi) { return (v < lo) ? lo : (v > hi ? hi : v); }
static float deg2rad(float d) { return d * (float)(M_PI / 180.0); }
static float smooth01(float x) { x = clampT(x, 0.0f, 1.0f); return x * x * (3.0f - 2.0f * x); }
static float randf(float min, float max) { return min + (float)rand() / (float)RAND_MAX * (max - min); }
static float lerp(float a, float b, float t) { return a + (b - a) * clampT(t, 0.0f, 1.0f); }

// --- Global State ---

// Camera
struct CameraSpherical {
    float r = 55.0f;
    float theta = 1.15f;
    float phi = -0.6f;
} g_cam;

// TPS Camera
float g_camX = 0, g_camY = -40, g_camZ = 20;

int g_winW = 1000, g_winH = 700;

// Inputs
bool g_leftDown = false, g_rightDown = false;
int g_lastX = 0, g_lastY = 0;
bool g_keyUp = false, g_keyDown = false, g_keyLeft = false, g_keyRight = false;

// Lighting & Env
bool g_light0On = true;
bool g_light1On = true;
bool g_shadowsOn = true;

// BONUS STATES
bool g_dayNightOn = false;
float g_timeOfDay = 0.5f; // 0.5 = Noon
int g_cameraMode = 0;
bool g_headlightOn = false;
bool g_rainOn = false;

// Robot
enum class RobotAction { STOP = 0, WALK, RUN, WISH_HNY };
RobotAction g_action = RobotAction::STOP;

float g_robotX = 0.0f;
float g_robotY = 0.0f;
float g_robotHeading = 180.0f; // Face -Y

// Joints & Animation
float g_shoulderL = 0, g_elbowL = 0, g_shoulderR = 0, g_elbowR = 0;
float g_hipL = 0, g_kneeL = 0, g_hipR = 0, g_kneeR = 0;
float g_shoulderYawL = 0, g_shoulderYawR = 0;
float g_armOffsetX = 0, g_torsoLean = 0, g_robotBow = 0, g_robotBobZ = 0;
float g_armOffsetZ = 0, g_armOffsetY = 0;

float g_timeSec = 0;
float g_animTime = 0;

// Effects
struct Particle {
    int type; // 0=Confetti, 1=Dust, 2=Rain
    float x, y, z;
    float vx, vy, vz;
    float r, g, b;
    float life;
};
std::vector<Particle> g_particles;
bool g_hnyEffectTriggered = false;

struct Star { float x, y, z, size; };
std::vector<Star> g_stars;

// Collision & Map
struct BuildingData { float x, z, radius; };
std::vector<BuildingData> g_buildings;

// Environment Consts
static const float GROUND_Z = -4.0f;
static const float SHADOW_Z = GROUND_Z + 0.02f;

// Satellite
bool g_satRevolutionOn = true; bool g_satRotationOn = true;
enum class Axis { X = 0, Y, Z }; Axis g_satAxis = Axis::Y;
float g_satOrbitDeg = 0, g_satSpinDeg = 0;
float g_orbitA = 7.0f, g_orbitB = 7.0f, g_orbitTiltX = 25.0f;

// --- Initialization ---
void initStars() {
    for (int i = 0; i < 300; i++) {
        float u = randf(-1, 1); float phi = randf(0, 2 * M_PI);
        float r = 250.0f;
        float x = r * sqrt(1 - u * u) * cos(phi);
        float y = r * sqrt(1 - u * u) * sin(phi);
        float z = r * u; if (z < 0) z = -z;
        g_stars.push_back({ x, y, z, randf(1.0f, 3.0f) });
    }
}

void initBuildings() {
    g_buildings.clear();
    // Towers
    g_buildings.push_back({ -40, 50, 4.0f });
    g_buildings.push_back({ 50, 40, 5.0f });
    g_buildings.push_back({ -35, -55, 3.5f });
    g_buildings.push_back({ 0, -70, 4.0f });
    g_buildings.push_back({ 40, -40, 3.5f });
    // Gates
    g_buildings.push_back({ 60, -20, 8.0f });
    g_buildings.push_back({ -50, 10, 8.0f });
}

// --- Visual Helpers ---
static void setColor(float r, float g, float b, float a = 1.0f) {
    GLfloat dif[] = { r, g, b, a };
    GLfloat amb[] = { r * 0.4f, g * 0.4f, b * 0.4f, a };
    glMaterialfv(GL_FRONT_AND_BACK, GL_DIFFUSE, dif);
    glMaterialfv(GL_FRONT_AND_BACK, GL_AMBIENT, amb);
    GLfloat noEmit[] = { 0,0,0,1 };
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, noEmit);
}

static void setEmissionColor(float r, float g, float b, float a = 1.0f) {
    GLfloat emit[] = { r, g, b, a };
    glMaterialfv(GL_FRONT_AND_BACK, GL_EMISSION, emit);
}

static void drawCube(float sx, float sy, float sz) {
    glPushMatrix(); glScalef(sx, sy, sz); glutSolidCube(1.0); glPopMatrix();
}

// --- Atmosphere & Lights ---
static void setAtmosphere() {
    glEnable(GL_FOG);
    float dayCol[3] = { 0.6f, 0.8f, 0.9f };
    float duskCol[3] = { 0.8f, 0.5f, 0.3f };
    float nightCol[3] = { 0.05f, 0.05f, 0.12f };

    float t = g_timeOfDay;
    float r, g, b;

    // Linear Interpolation for Sky Color
    if (t < 0.2f) { float p = t / 0.2f; r = lerp(nightCol[0], duskCol[0], p); g = lerp(nightCol[1], duskCol[1], p); b = lerp(nightCol[2], duskCol[2], p); }
    else if (t < 0.5f) { float p = (t - 0.2f) / 0.3f; r = lerp(duskCol[0], dayCol[0], p); g = lerp(duskCol[1], dayCol[1], p); b = lerp(duskCol[2], dayCol[2], p); }
    else if (t < 0.8f) { float p = (t - 0.5f) / 0.3f; r = lerp(dayCol[0], duskCol[0], p); g = lerp(dayCol[1], duskCol[1], p); b = lerp(dayCol[2], duskCol[2], p); }
    else { float p = (t - 0.8f) / 0.2f; r = lerp(duskCol[0], nightCol[0], p); g = lerp(duskCol[1], nightCol[1], p); b = lerp(duskCol[2], nightCol[2], p); }

    // If raining, desaturate/darken sky slightly
    if (g_rainOn) { r *= 0.6f; g *= 0.65f; b *= 0.7f; }

    GLfloat fogColor[] = { r, g, b, 1.0f };
    glFogfv(GL_FOG_COLOR, fogColor);
    glFogi(GL_FOG_MODE, GL_LINEAR);
    glFogf(GL_FOG_START, 40.0f);
    glFogf(GL_FOG_END, 180.0f);
    glClearColor(r, g, b, 1.0f);
}

static void setupLights() {
    glEnable(GL_LIGHTING);
    glEnable(GL_NORMALIZE);

    if (g_light0On) glEnable(GL_LIGHT0); else glDisable(GL_LIGHT0);
    if (g_light1On) glEnable(GL_LIGHT1); else glDisable(GL_LIGHT1);

    // Sun (Directional)
    float cycleAng = (g_timeOfDay * 2.0f * M_PI) - (M_PI / 2.0f);
    float sy = cos(cycleAng) * 80.0f;
    float sz = sin(cycleAng) * 80.0f;
    if (sz < -10) sz = -10;

    float intensity = std::max(0.0f, sin(cycleAng));
    if (g_rainOn) intensity *= 0.5f; // Rain darkens sun

    float ambInt = 0.1f + 0.15f * intensity;

    GLfloat pos0[] = { -30.0f, sy, sz, 0.0f };
    GLfloat dif0[] = { 1.0f * intensity, 0.95f * intensity, 0.9f * intensity, 1.0f };
    GLfloat amb0[] = { ambInt, ambInt, ambInt, 1.0f };
    glLightfv(GL_LIGHT0, GL_POSITION, pos0);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, dif0);
    glLightfv(GL_LIGHT0, GL_AMBIENT, amb0);

    // Fill Light
    GLfloat pos1[] = { 20.0f, -20.0f, 20.0f, 1.0f };
    float i = 0.2f + 0.1f * intensity;
    GLfloat dif1[] = { i, i, i + 0.1f, 1.0f };
    glLightfv(GL_LIGHT1, GL_POSITION, pos1);
    glLightfv(GL_LIGHT1, GL_DIFFUSE, dif1);

    // Headlight
    if (g_headlightOn) {
        glEnable(GL_LIGHT2);
        float headZ = GROUND_Z + 3.8f + 1.6f + 0.9f + g_robotBobZ;
        float rad = deg2rad(g_robotHeading);
        GLfloat pos[] = { g_robotX, g_robotY, headZ, 1.0f };
        GLfloat dir[] = { (float)sin(rad), -(float)cos(rad), -0.3f };
        GLfloat col[] = { 1.5f, 1.5f, 1.3f, 1.0f };
        glLightfv(GL_LIGHT2, GL_POSITION, pos);
        glLightfv(GL_LIGHT2, GL_SPOT_DIRECTION, dir);
        glLightf(GL_LIGHT2, GL_SPOT_CUTOFF, 30.0f);
        glLightf(GL_LIGHT2, GL_SPOT_EXPONENT, 15.0f);
        glLightfv(GL_LIGHT2, GL_DIFFUSE, col);
        glLightfv(GL_LIGHT2, GL_SPECULAR, col);
        glLightf(GL_LIGHT2, GL_LINEAR_ATTENUATION, 0.02f);
    }
    else glDisable(GL_LIGHT2);
}

// --- Particles (Confetti, Dust, Rain) ---
static void spawnHNYParticles() {
    for (int i = 0; i < 80; i++) {
        Particle p; p.type = 0;
        p.x = g_robotX + randf(-0.5f, 0.5f); p.y = g_robotY + randf(-0.5f, 0.5f); p.z = 2.5f;
        float ang = randf(0, 6.28f); float speed = randf(2.0f, 6.0f);
        p.vx = cos(ang) * speed; p.vy = sin(ang) * speed; p.vz = randf(3.0f, 7.0f);
        int colType = rand() % 3;
        if (colType == 0) { p.r = 1.0f; p.g = 0.2f; p.b = 0.2f; }
        else if (colType == 1) { p.r = 1.0f; p.g = 0.9f; p.b = 0.1f; }
        else { p.r = 1.0f; p.g = 1.0f; p.b = 1.0f; }
        p.life = 1.0f; g_particles.push_back(p);
    }
}

static void spawnRunningDust() {
    for (int i = 0; i < 3; i++) {
        Particle p; p.type = 1;
        float rad = deg2rad(g_robotHeading);
        float backX = -sin(rad) * -0.5f; float backY = cos(rad) * -0.5f;
        p.x = g_robotX + randf(-1.0f, 1.0f) + backX; p.y = g_robotY + randf(-1.0f, 1.0f) + backY;
        p.z = GROUND_Z + 0.1f;
        float speed = randf(1.0f, 3.0f);
        p.vx = -sin(rad) * speed * -1.0f + randf(-0.5f, 0.5f);
        p.vy = cos(rad) * speed * -1.0f + randf(-0.5f, 0.5f);
        p.vz = randf(0.5f, 2.0f);
        p.r = 0.9f; p.g = 0.9f; p.b = 0.95f; p.life = 1.0f;
        g_particles.push_back(p);
    }
}

static void spawnRain() {
    // Rain falling globally across the visible area
    // Increased spawn rate and range for global feel
    for (int i = 0; i < 50; i++) {
        Particle p; p.type = 2;
        // Global range around robot (camera follows robot anyway)
        // Using +/- 150.0f covers the entire village area
        p.x = g_robotX + randf(-150.0f, 150.0f);
        p.y = g_robotY + randf(-150.0f, 150.0f);
        p.z = 90.0f; // Start high up
        p.vx = 2.0f; p.vy = 2.0f; // Wind
        p.vz = -50.0f; // Fall fast
        p.r = 0.7f; p.g = 0.8f; p.b = 1.0f; // Rain color
        p.life = 1.0f;
        g_particles.push_back(p);
    }
}

static void updateParticles(float dt) {
    // If rain on, spawn rain
    if (g_rainOn) spawnRain();

    for (auto& p : g_particles) {
        p.x += p.vx * dt; p.y += p.vy * dt; p.z += p.vz * dt;

        if (p.type == 0) { // Confetti
            p.vz -= 12.0f * dt; p.life -= dt * 0.9f;
        }
        else if (p.type == 1) { // Dust
            p.vz *= 0.9f; p.life -= dt * 2.5f;
        }
        else if (p.type == 2) { // Rain
            if (p.z < GROUND_Z) p.life = 0; // Die on ground
        }
    }
    g_particles.erase(std::remove_if(g_particles.begin(), g_particles.end(),
        [](const Particle& p) { return p.life <= 0; }), g_particles.end());
}

static void drawParticles() {
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE); // Additive helps visibility

    // Draw dots
    glPointSize(3.0f);
    glBegin(GL_POINTS);
    for (const auto& p : g_particles) {
        if (p.type == 2) continue; // Rain is lines
        glColor4f(p.r, p.g, p.b, p.type == 0 ? p.life : p.life * 0.5f);
        glVertex3f(p.x, p.y, p.z);
    }
    glEnd();

    // Draw Rain Lines
    glLineWidth(1.0f);
    glBegin(GL_LINES);
    for (const auto& p : g_particles) {
        if (p.type != 2) continue;
        glColor4f(p.r, p.g, p.b, 0.4f);
        glVertex3f(p.x, p.y, p.z);
        glVertex3f(p.x + p.vx * 0.05f, p.y + p.vy * 0.05f, p.z + p.vz * 0.05f); // Trail
    }
    glEnd();

    glDisable(GL_BLEND);
    glEnable(GL_LIGHTING);
}

// --- Medieval Architecture ---
static void drawMedievalTower(float h, float w) {
    glPushMatrix();
    glTranslatef(0, 0, h * 0.5f);
    setColor(0.55f, 0.55f, 0.6f); drawCube(w, w, h);
    glTranslatef(0, 0, h * 0.5f);
    setColor(0.6f, 0.6f, 0.65f); drawCube(w * 1.2f, w * 1.2f, h * 0.1f);
    glTranslatef(0, 0, h * 0.05f + w * 0.1f);
    setColor(0.5f, 0.2f, 0.2f); glRotatef(45, 0, 0, 1); glutSolidCone(w * 0.9f, h * 0.4f, 8, 2);

    // Window lights up at night
    glPushMatrix();
    glTranslatef(w * 0.51f, 0, -h * 0.2f);
    bool isNight = (g_timeOfDay < 0.2f || g_timeOfDay > 0.8f);
    if (isNight) {
        setEmissionColor(1.0f, 0.9f, 0.2f, 1.0f); // Warm Glow
        setColor(1.0f, 1.0f, 0.5f);
    }
    else {
        setEmissionColor(0, 0, 0);
        setColor(0.2f, 0.2f, 0.2f);
    }
    drawCube(0.1f, w * 0.4f, w * 0.6f);
    setEmissionColor(0, 0, 0);
    glPopMatrix();

    glPopMatrix();
}

static void drawCastleGate(float h, float w) {
    glPushMatrix();
    auto pillar = [&](float tx) {
        glPushMatrix(); glTranslatef(tx, 0, h * 0.4f);
        setColor(0.5f, 0.5f, 0.55f); drawCube(w * 0.5f, w * 0.5f, h * 0.8f);
        glTranslatef(0, 0, h * 0.4f); setColor(0.5f, 0.2f, 0.2f); glutSolidCone(w * 0.4f, h * 0.3f, 8, 2);
        glPopMatrix();
        };
    pillar(-w * 0.8f); pillar(w * 0.8f);
    glTranslatef(0, 0, h * 0.6f); setColor(0.45f, 0.45f, 0.5f); drawCube(w * 1.5f, w * 0.4f, h * 0.4f);
    glPopMatrix();
}

static void drawVillage() {
    struct BldgDef { float h, w; int type; };
    BldgDef defs[] = {
        {30, 5, 0}, {35, 6, 0}, {25, 4, 0}, {22, 5, 0}, {20, 4, 0}, {28, 5, 1}, {25, 8, 1}
    };
    if (g_buildings.empty()) initBuildings();
    for (size_t i = 0; i < g_buildings.size(); i++) {
        glPushMatrix();
        glTranslatef(g_buildings[i].x, g_buildings[i].z, GROUND_Z);
        BldgDef d = defs[i % 7];
        if (d.type == 0) drawMedievalTower(d.h, d.w);
        else drawCastleGate(d.h, d.w);
        glPopMatrix();
    }
}

// --- Update Logic ---
static void update(float dt) {
    g_timeSec += dt;
    if (g_dayNightOn) {
        g_timeOfDay += dt * 0.05f;
        if (g_timeOfDay > 1.0f) g_timeOfDay -= 1.0f;
    }

    g_armOffsetX = 0; g_armOffsetY = 0; g_armOffsetZ = 0;
    g_robotBow = 0; g_robotBobZ = 0; g_shoulderYawL = 0; g_shoulderYawR = 0;
    g_torsoLean = g_torsoLean * 0.9f;

    bool isMoving = false; float moveSpeed = 0;

    if (g_action == RobotAction::WALK || g_action == RobotAction::RUN) {
        float turnSpeed = 150.0f * dt;
        moveSpeed = (g_action == RobotAction::RUN) ? 20.0f : 8.0f;

        if (g_keyLeft) g_robotHeading += turnSpeed;
        if (g_keyRight) g_robotHeading -= turnSpeed;

        if (g_keyUp || g_keyDown) {
            float dir = g_keyUp ? 1.0f : -1.0f;
            float rad = deg2rad(g_robotHeading);
            float nextX = g_robotX + sin(rad) * moveSpeed * dt * dir;
            float nextY = g_robotY - cos(rad) * moveSpeed * dt * dir;

            bool collided = false;
            for (const auto& b : g_buildings) {
                float dist = sqrt(pow(nextX - b.x, 2) + pow(nextY - b.z, 2));
                if (dist < (b.radius + 1.5f)) { collided = true; break; }
            }
            if (!collided) { g_robotX = nextX; g_robotY = nextY; isMoving = true; }
        }

        if (isMoving) {
            float animSpeed = (g_action == RobotAction::RUN) ? 16.0f : 9.0f;
            g_animTime += dt * animSpeed;
            float s = sin(g_animTime); float c = cos(g_animTime);
            float armAmp = (g_action == RobotAction::RUN) ? 60.0f : 35.0f;
            float legAmp = (g_action == RobotAction::RUN) ? 50.0f : 35.0f;

            if (g_action == RobotAction::RUN && g_keyUp) g_torsoLean = 25.0f;
            else if (g_action == RobotAction::RUN && g_keyDown) g_torsoLean = -10.0f;

            g_hipL = legAmp * s; g_hipR = -legAmp * s;
            g_shoulderL = -armAmp * s; g_shoulderR = armAmp * s;

            float kneeAmp = (g_action == RobotAction::RUN) ? 80.0f : 30.0f;
            g_kneeL = (s > 0) ? s * kneeAmp : 0.0f; g_kneeR = (s < 0) ? -s * kneeAmp : 0.0f;

            float elbowBase = -10.0f;
            g_elbowL = elbowBase - ((s < 0) ? -s * 30.0f : 0.0f);
            g_elbowR = elbowBase - ((s > 0) ? s * 30.0f : 0.0f);

            g_robotBobZ = std::abs(c) * ((g_action == RobotAction::RUN) ? 0.3f : 0.1f);

            if (g_action == RobotAction::RUN) {
                static float dustTimer = 0; dustTimer += dt;
                if (dustTimer > 0.02f) { spawnRunningDust(); dustTimer = 0; }
            }
        }
        else {
            float f = 0.15f;
            g_shoulderL *= (1 - f); g_shoulderR *= (1 - f); g_hipL *= (1 - f); g_hipR *= (1 - f);
            g_kneeL *= (1 - f); g_kneeR *= (1 - f); g_elbowL *= (1 - f); g_elbowR *= (1 - f);
        }
    }
    else if (g_action == RobotAction::STOP) {
        float f = 0.1f;
        g_shoulderL *= (1 - f); g_shoulderR *= (1 - f); g_hipL *= (1 - f); g_hipR *= (1 - f);
        g_kneeL *= (1 - f); g_kneeR *= (1 - f); g_elbowL *= (1 - f); g_elbowR *= (1 - f);
    }
    else if (g_action == RobotAction::WISH_HNY) {
        g_hipL = g_hipR = 0; g_kneeL = g_kneeR = 0;
        float t = std::fmod(g_timeSec, 4.0f);
        float raise = 0, bow = 0;
        if (t < 1.0f) { raise = smooth01(t); g_hnyEffectTriggered = false; }
        else if (t < 1.8f) {
            raise = 1.0f; bow = smooth01((t - 1.0f) / 0.8f);
            if (!g_hnyEffectTriggered && t > 1.2f) { spawnHNYParticles(); g_hnyEffectTriggered = true; }
        }
        else if (t < 2.8f) { raise = 1.0f; bow = 1.0f; }
        else { float ret = smooth01(t - 2.8f); raise = 1.0f - ret; bow = 1.0f - ret; }

        float shFwd = -50.0f * raise;
        g_shoulderL = shFwd; g_shoulderR = shFwd;
        g_elbowL = -90.0f * raise; g_elbowR = -90.0f * raise;
        g_shoulderYawL = -45.0f * raise; g_shoulderYawR = 45.0f * raise;
        g_armOffsetX = 0.55f * raise; g_armOffsetY = -0.3f * raise;
        g_robotBow = 40.0f * bow; g_robotBobZ = -0.1f * bow;
    }

    updateParticles(dt);
    if (g_satRevolutionOn) g_satOrbitDeg += 40.0f * dt;
    if (g_satRotationOn) g_satSpinDeg += 100.0f * dt;
}

// --- Robot Rendering ---
struct RobotPose {
    float sL, sR, eL, eR, hL, hR, kL, kR;
    float bow, lean, yawL, yawR, armOffX, armOffY;
};

static void drawRobotModel(const RobotPose& p, bool shadowMode, float alpha = 1.0f) {
    const float torsoW = 2.4f, torsoD = 1.4f, torsoH = 3.2f;
    const float headR = 0.9f;
    const float armL1 = 1.6f, armL2 = 1.4f, legL1 = 1.9f, legL2 = 1.7f, limbT = 0.5f;

    float hipX = torsoW * 0.25f; float hipZ = -torsoH * 0.5f;

    auto drawLeg = [&](float side, float hipAng, float kneeAng) {
        glPushMatrix();
        glTranslatef(side * hipX, 0, hipZ);
        glRotatef(hipAng, 1, 0, 0);
        glTranslatef(0, 0, -legL1 * 0.5f);
        if (!shadowMode) setColor(0.25f, 0.25f, 0.3f, alpha); drawCube(limbT * 1.1f, limbT * 1.1f, legL1);
        glTranslatef(0, 0, -legL1 * 0.5f);
        glRotatef(kneeAng, 1, 0, 0);
        glTranslatef(0, 0, -legL2 * 0.5f);
        if (!shadowMode) setColor(0.2f, 0.2f, 0.25f, alpha); drawCube(limbT, limbT, legL2);
        glTranslatef(0, -0.2f, -legL2 * 0.5f - 0.1f);
        if (!shadowMode) setColor(0.1f, 0.1f, 0.1f, alpha); drawCube(0.6f, 1.1f, 0.2f);
        glPopMatrix();
        };
    drawLeg(1.0f, p.hL, p.kL); drawLeg(-1.0f, p.hR, p.kR);

    glPushMatrix();
    glTranslatef(0, 0, hipZ); glRotatef(p.bow, 1, 0, 0); glRotatef(p.lean, 1, 0, 0); glTranslatef(0, 0, -hipZ);

    if (!shadowMode) setColor(0.2f, 0.4f, 0.7f, alpha); drawCube(torsoW, torsoD, torsoH);

    glPushMatrix();
    glTranslatef(0, 0, torsoH * 0.5f + headR * 0.8f);
    if (!shadowMode) setColor(0.95f, 0.95f, 0.95f, alpha); glutSolidSphere(headR, 20, 20);

    // Headlight (Volumetric)
    if (g_headlightOn && !shadowMode) {
        glPushAttrib(GL_ALL_ATTRIB_BITS);
        glDisable(GL_LIGHTING); glDisable(GL_CULL_FACE); glDepthMask(GL_FALSE);
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE);
        glPushMatrix();
        glTranslatef(0.0f, -0.85f, 0.1f);
        glRotatef(90, 1, 0, 0);
        glColor4f(1.0f, 1.0f, 0.8f, 0.15f);
        glutSolidCone(3.5f, 15.0f, 16, 1);
        glPopMatrix();
        glPopAttrib();
    }

    if (!shadowMode) { // Face at -Y
        glDisable(GL_LIGHTING);
        glColor4f(1.0f, 0.6f, 0.6f, alpha);
        glPushMatrix(); glTranslatef(0.4f, -0.75f, -0.2f); glutSolidSphere(0.15f, 10, 10); glPopMatrix();
        glPushMatrix(); glTranslatef(-0.4f, -0.75f, -0.2f); glutSolidSphere(0.15f, 10, 10); glPopMatrix();
        glColor4f(0.1f, 0.1f, 0.1f, alpha);
        glPushMatrix(); glTranslatef(0.3f, -0.8f, 0.1f); glutSolidSphere(0.1f, 10, 10); glPopMatrix();
        glPushMatrix(); glTranslatef(-0.3f, -0.8f, 0.1f); glutSolidSphere(0.1f, 10, 10); glPopMatrix();
        glColor4f(0.8f, 0.2f, 0.2f, alpha);
        glPushMatrix(); glTranslatef(0, -0.85f, -0.25f); glScalef(1, 0.5f, 0.5f); glutSolidSphere(0.15f, 10, 10); glPopMatrix();
        glEnable(GL_LIGHTING);
    }
    glPopMatrix();

    float shX = torsoW * 0.5f + limbT * 0.5f; float shZ = torsoH * 0.35f;

    auto drawArm = [&](float side, float shAng, float elAng, float yaw, float offX, float offY) {
        glPushMatrix();
        glTranslatef(side * shX, 0, shZ);
        glTranslatef((side > 0) ? -offX : offX, offY, 0);
        glRotatef(shAng, 1, 0, 0); glRotatef(yaw, 0, 0, 1);
        glTranslatef(0, 0, -armL1 * 0.5f);
        if (!shadowMode) setColor(0.3f, 0.5f, 0.8f, alpha); drawCube(limbT, limbT, armL1);
        glTranslatef(0, 0, -armL1 * 0.5f);
        glRotatef(elAng, 1, 0, 0);
        glTranslatef(0, 0, -armL2 * 0.5f);
        if (!shadowMode) setColor(0.9f, 0.9f, 0.9f, alpha); drawCube(limbT * 0.9f, limbT * 0.9f, armL2);
        glTranslatef(0, 0, -armL2 * 0.5f - 0.15f);
        if (!shadowMode) setColor(0.2f, 0.2f, 0.2f, alpha); drawCube(0.4f, 0.4f, 0.4f);
        glPopMatrix();
        };
    drawArm(1.0f, p.sL, p.eL, p.yawL, p.armOffX, p.armOffY);
    drawArm(-1.0f, p.sR, p.eR, p.yawR, p.armOffX, p.armOffY);
    glPopMatrix();
}

static void drawCurrentRobot(bool shadowMode) {
    RobotPose p;
    p.sL = g_shoulderL; p.sR = g_shoulderR; p.eL = g_elbowL; p.eR = g_elbowR;
    p.hL = g_hipL; p.hR = g_hipR; p.kL = g_kneeL; p.kR = g_kneeR;
    p.bow = g_robotBow; p.lean = g_torsoLean;
    p.yawL = g_shoulderYawL; p.yawR = g_shoulderYawR; p.armOffX = g_armOffsetX; p.armOffY = g_armOffsetY;

    glPushMatrix();
    glTranslatef(g_robotX, g_robotY, 0.0f); glRotatef(g_robotHeading, 0, 0, 1);
    float legH = 1.9f + 1.7f + 0.2f; float torsoOff = 3.2f * 0.5f; float baseZ = GROUND_Z + legH + torsoOff;
    glTranslatef(0, 0, baseZ + g_robotBobZ);
    drawRobotModel(p, shadowMode);
    glPopMatrix();
}

static void makeShadowMatrix(float out[16], const float plane[4], const float light[4]) {
    float dot = plane[0] * light[0] + plane[1] * light[1] + plane[2] * light[2] + plane[3] * light[3];
    out[0] = dot - light[0] * plane[0]; out[4] = -light[0] * plane[1]; out[8] = -light[0] * plane[2]; out[12] = -light[0] * plane[3];
    out[1] = -light[1] * plane[0]; out[5] = dot - light[1] * plane[1]; out[9] = -light[1] * plane[2]; out[13] = -light[1] * plane[3];
    out[2] = -light[2] * plane[0]; out[6] = -light[2] * plane[1]; out[10] = dot - light[2] * plane[2]; out[14] = -light[2] * plane[3];
    out[3] = -light[3] * plane[0]; out[7] = -light[3] * plane[1]; out[11] = -light[3] * plane[2]; out[15] = dot - light[3] * plane[3];
}

static void renderShadow() {
    if (!g_shadowsOn || !g_light0On) return;
    float plane[4] = { 0.0f, 0.0f, 1.0f, -SHADOW_Z };

    // Light Position for Shadow (Use Sun pos)
    float cycleAng = (g_timeOfDay * 2.0f * M_PI) - (M_PI / 2.0f);
    float sy = cos(cycleAng) * 80.0f; float sz = sin(cycleAng) * 80.0f;
    if (sz < 0) sz = -sz;
    if (!g_dayNightOn) { sy = 50.0f; sz = 80.0f; }
    float lightPos[] = { -30.0f, sy, sz, 0.0f };

    float m[16]; makeShadowMatrix(m, plane, lightPos);

    glClear(GL_STENCIL_BUFFER_BIT);
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(GL_ALWAYS, 1, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);

    glDisable(GL_LIGHTING); glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    glPushMatrix(); glMultMatrixf(m);
    glColor4f(0.0f, 0.1f, 0.0f, 0.3f);
    glStencilFunc(GL_NOTEQUAL, 1, 0xFF);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    drawCurrentRobot(true);
    glPopMatrix();

    glDisable(GL_BLEND); glEnable(GL_DEPTH_TEST); glEnable(GL_LIGHTING);
    glDisable(GL_STENCIL_TEST);
}

// --- Satellite ---
struct Vec3 { float x, y, z; };
static Vec3 mix(Vec3 a, Vec3 b) { return { (a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, (a.z + b.z) * 0.5f }; }
static void drawTetra(Vec3 a, Vec3 b, Vec3 c, Vec3 d, int lvl) {
    if (lvl == 0) {
        auto tri = [](Vec3 p1, Vec3 p2, Vec3 p3, float r, float g, float bl) {
            Vec3 u = { p2.x - p1.x, p2.y - p1.y, p2.z - p1.z };
            Vec3 v = { p3.x - p1.x, p3.y - p1.y, p3.z - p1.z };
            float nx = u.y * v.z - u.z * v.y; float ny = u.z * v.x - u.x * v.z; float nz = u.x * v.y - u.y * v.x;
            float len = sqrt(nx * nx + ny * ny + nz * nz);
            glNormal3f(nx / len, ny / len, nz / len); setColor(r, g, bl);
            glVertex3f(p1.x, p1.y, p1.z); glVertex3f(p2.x, p2.y, p2.z); glVertex3f(p3.x, p3.y, p3.z);
            };
        glBegin(GL_TRIANGLES);
        tri(a, c, b, 1.0f, 0.2f, 0.2f); tri(a, d, c, 0.2f, 1.0f, 0.2f);
        tri(a, b, d, 0.2f, 0.2f, 1.0f); tri(b, c, d, 1.0f, 1.0f, 0.2f);
        glEnd(); return;
    }
    Vec3 ab = mix(a, b), ac = mix(a, c), ad = mix(a, d), bc = mix(b, c), bd = mix(b, d), cd = mix(c, d);
    drawTetra(a, ab, ac, ad, lvl - 1); drawTetra(ab, b, bc, bd, lvl - 1);
    drawTetra(ac, bc, c, cd, lvl - 1); drawTetra(ad, bd, cd, d, lvl - 1);
}
static void drawSatellite() {
    glPushMatrix();
    glTranslatef(g_robotX, g_robotY, 0.0f);
    float rad = deg2rad(g_satOrbitDeg);
    float x = g_orbitA * cos(rad), y = g_orbitB * sin(rad);
    float tx = deg2rad(g_orbitTiltX);
    glTranslatef(x, y * cos(tx), y * sin(tx) + 2.0f);
    if (g_satRotationOn) {
        if (g_satAxis == Axis::X) glRotatef(g_satSpinDeg, 1, 0, 0);
        else if (g_satAxis == Axis::Y) glRotatef(g_satSpinDeg, 0, 1, 0);
        else if (g_satAxis == Axis::Z) glRotatef(g_satSpinDeg, 0, 0, 1);
    }
    float s = 1.5f;
    drawTetra({ s,s,s }, { s,-s,-s }, { -s,s,-s }, { -s,-s,s }, 2);
    glPopMatrix();
}

static void drawGrassFloor() {
    glDisable(GL_LIGHTING);
    float size = 200.0f; int tiles = 80; float step = (size * 2) / tiles;
    glBegin(GL_QUADS); glNormal3f(0, 0, 1);
    for (int i = 0; i < tiles; i++) {
        for (int j = 0; j < tiles; j++) {
            float x = -size + i * step; float y = -size + j * step;
            if ((i + j) % 2 == 0) glColor3f(0.25f, 0.55f, 0.25f); else glColor3f(0.20f, 0.48f, 0.20f);
            glVertex3f(x, y, GROUND_Z); glVertex3f(x + step, y, GROUND_Z);
            glVertex3f(x + step, y + step, GROUND_Z); glVertex3f(x, y + step, GROUND_Z);
        }
    }
    glEnd(); glEnable(GL_LIGHTING);
}

static void drawStars() {
    if (g_timeOfDay > 0.2f && g_timeOfDay < 0.8f) return;
    glDisable(GL_LIGHTING);
    glPointSize(2.0f);
    glBegin(GL_POINTS);
    float alpha = 1.0f;
    if (g_timeOfDay <= 0.2f) alpha = 1.0f - (g_timeOfDay / 0.2f);
    if (g_timeOfDay >= 0.8f) alpha = (g_timeOfDay - 0.8f) / 0.2f;
    glColor4f(1, 1, 1, alpha);
    for (const auto& s : g_stars) glVertex3f(s.x, s.y, s.z);
    glEnd();
    glEnable(GL_LIGHTING);
}

static void display() {
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);

    // Camera
    glMatrixMode(GL_PROJECTION); glLoadIdentity();
    gluPerspective(45.0, (double)g_winW / g_winH, 0.1, 400.0);
    glMatrixMode(GL_MODELVIEW); glLoadIdentity();

    // Camera Logic
    float headZ = GROUND_Z + 3.8f + 1.6f + 0.9f + g_robotBobZ;
    float rad = deg2rad(g_robotHeading);

    if (g_cameraMode == 1) { // FPV
        float eyeX = g_robotX + sin(rad) * 0.8f;
        float eyeY = g_robotY - cos(rad) * 0.8f;
        float lookX = g_robotX + sin(rad) * 10.0f;
        float lookY = g_robotY - cos(rad) * 10.0f;
        gluLookAt(eyeX, eyeY, headZ, lookX, lookY, headZ - 0.5f, 0, 0, 1);
    }
    else if (g_cameraMode == 2) { // TPS
        float targetX = g_robotX - sin(rad) * 15.0f;
        float targetY = g_robotY + cos(rad) * 15.0f;
        float targetZ = headZ + 8.0f;
        g_camX += (targetX - g_camX) * 0.1f;
        g_camY += (targetY - g_camY) * 0.1f;
        g_camZ += (targetZ - g_camZ) * 0.1f;
        gluLookAt(g_camX, g_camY, g_camZ, g_robotX, g_robotY, headZ, 0, 0, 1);
    }
    else { // Orbit
        float targetX = g_robotX, targetY = g_robotY;
        float st = std::sin(g_cam.theta), ct = std::cos(g_cam.theta);
        float cx = targetX + g_cam.r * st * std::cos(g_cam.phi);
        float cy = targetY + g_cam.r * st * std::sin(g_cam.phi);
        float cz = g_cam.r * ct;
        gluLookAt(cx, cy, cz, targetX, targetY, 0, 0, 0, 1);
    }

    setAtmosphere();
    setupLights();

    drawGrassFloor();
    drawStars();
    drawVillage();
    renderShadow();
    if (g_cameraMode != 1) drawCurrentRobot(false);
    drawParticles();
    drawSatellite();

    glutSwapBuffers();
}

static void reshape(int w, int h) { g_winW = w; g_winH = h; glViewport(0, 0, w, h); }
static void idle() {
    static int lastTime = 0; int now = glutGet(GLUT_ELAPSED_TIME);
    float dt = (now - lastTime) / 1000.0f; lastTime = now;
    if (dt > 0.1f) dt = 0.1f;
    update(dt); glutPostRedisplay();
}

static void specialDown(int key, int x, int y) {
    if (key == GLUT_KEY_UP) g_keyUp = true; if (key == GLUT_KEY_DOWN) g_keyDown = true;
    if (key == GLUT_KEY_LEFT) g_keyLeft = true; if (key == GLUT_KEY_RIGHT) g_keyRight = true;
}
static void specialUp(int key, int x, int y) {
    if (key == GLUT_KEY_UP) g_keyUp = false; if (key == GLUT_KEY_DOWN) g_keyDown = false;
    if (key == GLUT_KEY_LEFT) g_keyLeft = false; if (key == GLUT_KEY_RIGHT) g_keyRight = false;
}
static void mouse(int button, int state, int x, int y) { if (button == GLUT_LEFT_BUTTON) g_leftDown = (state == GLUT_DOWN); g_lastX = x; g_lastY = y; }
static void mouseWheel(int wheel, int direction, int x, int y) { g_cam.r -= direction * 2.0f; g_cam.r = clampT(g_cam.r, 5.0f, 150.0f); glutPostRedisplay(); }
static void motion(int x, int y) {
    if (g_leftDown) { g_cam.phi += (x - g_lastX) * 0.005f; g_cam.theta += (y - g_lastY) * 0.005f; g_cam.theta = clampT(g_cam.theta, 0.01f, 3.1f); }
    g_lastX = x; g_lastY = y; glutPostRedisplay();
}

enum MenuID {
    M_NONE = 0, M_L0_ON, M_L0_OFF, M_L1_ON, M_L1_OFF, M_STOP, M_WALK, M_RUN, M_WISH_HNY, M_SAT_REV_ON, M_SAT_REV_OFF, M_SAT_ROT_ON, M_SAT_ROT_OFF, M_SAT_AXIS_X, M_SAT_AXIS_Y, M_SAT_AXIS_Z, M_EXIT,
    M_BONUS_DAY, M_BONUS_NIGHT, M_BONUS_FPV, M_BONUS_ORBIT, M_BONUS_TPS, M_BONUS_HL_ON, M_BONUS_HL_OFF, M_BONUS_RAIN_ON, M_BONUS_RAIN_OFF
};

static void menuFunc(int id) {
    switch (id) {
    case M_L0_ON: g_light0On = true; break; case M_L0_OFF: g_light0On = false; break;
    case M_L1_ON: g_light1On = true; break; case M_L1_OFF: g_light1On = false; break;
    case M_STOP: g_action = RobotAction::STOP; break; case M_WALK: g_action = RobotAction::WALK; break;
    case M_RUN: g_action = RobotAction::RUN; break; case M_WISH_HNY: g_action = RobotAction::WISH_HNY; break;
    case M_SAT_REV_ON: g_satRevolutionOn = true; break; case M_SAT_REV_OFF: g_satRevolutionOn = false; break;
    case M_SAT_ROT_ON: g_satRotationOn = true; break; case M_SAT_ROT_OFF: g_satRotationOn = false; break;
    case M_SAT_AXIS_X: g_satAxis = Axis::X; break; case M_SAT_AXIS_Y: g_satAxis = Axis::Y; break; case M_SAT_AXIS_Z: g_satAxis = Axis::Z; break;
        // BONUS
    case M_BONUS_DAY: g_dayNightOn = true; break; case M_BONUS_NIGHT: g_dayNightOn = false; g_timeOfDay = 0.5f; break;
    case M_BONUS_FPV: g_cameraMode = 1; break; case M_BONUS_TPS: g_cameraMode = 2; break; case M_BONUS_ORBIT: g_cameraMode = 0; break;
    case M_BONUS_HL_ON: g_headlightOn = true; break; case M_BONUS_HL_OFF: g_headlightOn = false; break;
    case M_BONUS_RAIN_ON: g_rainOn = true; break; case M_BONUS_RAIN_OFF: g_rainOn = false; break;
    case M_EXIT: exit(0); break;
    } glutPostRedisplay();
}

static void createMenu() {
    int m_l0 = glutCreateMenu(menuFunc); glutAddMenuEntry("On", M_L0_ON); glutAddMenuEntry("Off", M_L0_OFF);
    int m_l1 = glutCreateMenu(menuFunc); glutAddMenuEntry("On", M_L1_ON); glutAddMenuEntry("Off", M_L1_OFF);
    int m_light_ctrl = glutCreateMenu(menuFunc); glutAddSubMenu("LIGHT-0", m_l0); glutAddSubMenu("LIGHT-1", m_l1);
    int m_robot = glutCreateMenu(menuFunc); glutAddMenuEntry("Stop", M_STOP); glutAddMenuEntry("Walk", M_WALK); glutAddMenuEntry("Run", M_RUN); glutAddMenuEntry("Wish Happy New Year", M_WISH_HNY);
    int m_sat_rot = glutCreateMenu(menuFunc); glutAddMenuEntry("On", M_SAT_ROT_ON); glutAddMenuEntry("Off", M_SAT_ROT_OFF); glutAddMenuEntry("X Axis", M_SAT_AXIS_X); glutAddMenuEntry("Y Axis", M_SAT_AXIS_Y); glutAddMenuEntry("Z Axis", M_SAT_AXIS_Z);
    int m_sat = glutCreateMenu(menuFunc); glutAddMenuEntry("Revolution On", M_SAT_REV_ON); glutAddMenuEntry("Revolution Off", M_SAT_REV_OFF); glutAddSubMenu("Rotation", m_sat_rot);

    int m_bonus = glutCreateMenu(menuFunc);
    glutAddMenuEntry("Rain On", M_BONUS_RAIN_ON); glutAddMenuEntry("Rain Off", M_BONUS_RAIN_OFF);
    glutAddMenuEntry("Day/Night On", M_BONUS_DAY); glutAddMenuEntry("Day/Night Off", M_BONUS_NIGHT);
    glutAddMenuEntry("Camera: FPV", M_BONUS_FPV); glutAddMenuEntry("Camera: TPS", M_BONUS_TPS); glutAddMenuEntry("Camera: Orbit", M_BONUS_ORBIT);
    glutAddMenuEntry("Headlight On", M_BONUS_HL_ON); glutAddMenuEntry("Headlight Off", M_BONUS_HL_OFF);

    glutCreateMenu(menuFunc);
    glutAddSubMenu("LIGHTING CONTROL", m_light_ctrl);
    glutAddSubMenu("ROBOT ACTIONS", m_robot);
    glutAddSubMenu("SATELLITE CONTROL", m_sat);
    glutAddSubMenu("BONUS FEATURES", m_bonus);
    glutAddMenuEntry("EXIT", M_EXIT);
    glutAttachMenu(GLUT_RIGHT_BUTTON);
}

int main(int argc, char** argv) {
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB | GLUT_DEPTH | GLUT_STENCIL);
    glutInitWindowSize(g_winW, g_winH);
    glutCreateWindow("CG Term Project: Final Deluxe");
    glEnable(GL_DEPTH_TEST); glEnable(GL_CULL_FACE);
    initStars();
    initBuildings();
    setAtmosphere();
    createMenu();
    glutDisplayFunc(display); glutReshapeFunc(reshape); glutIdleFunc(idle);
    glutMouseFunc(mouse); glutMouseWheelFunc(mouseWheel); glutMotionFunc(motion);
    glutSpecialFunc(specialDown); glutSpecialUpFunc(specialUp);
    glutMainLoop();
    return 0;
}