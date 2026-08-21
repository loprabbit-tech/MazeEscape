#include "raylib.h"
#include "raymath.h"
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define W 17
#define H 17
#define CELL 2.0f
#define MAX_TRAPS 32

typedef struct { int x, y; } Point;
typedef enum { WALL, PATH } Cell;
typedef enum { SPIKES, HIDDEN_SPIKES, MINE, LAVA, LASER, TRAP_WALL, GUILLOTINE, SPEAR } TrapKind;
typedef enum { PLAYING, WON, LOST } State;
typedef struct {
    Point p;
    TrapKind kind;
    bool triggered, armed, detonated;
    float timer;
    int axis;
} Trap;
typedef struct {
    Cell cells[H][W];
    Point start, exit;
    Trap traps[MAX_TRAPS];
    int trapCount;
} Maze;

static const int DX[4] = { 0, 0, -1, 1 };
static const int DY[4] = { -1, 1, 0, 0 };
static Texture2D concreteTexture, stoneTexture, lavaTexture, metalTexture;
static Model concreteModel, stoneModel, lavaModel, metalModel;
static unsigned int textureRandomState;

static float TextureRandom(float minimum, float maximum) {
    textureRandomState = 1664525u*textureRandomState + 1013904223u;
    float unit = (float)(textureRandomState & 0xffffu)/65535.0f;
    return minimum + unit*(maximum-minimum);
}

static void AddNoise(Image *image, int count, Color base, float variation) {
    for(int i=0;i<count;++i) {
        int x=(int)TextureRandom(0,(float)image->width), y=(int)TextureRandom(0,(float)image->height);
        int delta=(int)TextureRandom(-variation,variation);
        Color c={
            (unsigned char)Clamp(base.r+delta,0,255),(unsigned char)Clamp(base.g+delta,0,255),
            (unsigned char)Clamp(base.b+delta,0,255),(unsigned char)TextureRandom(25,95)
        };
        int size=(int)TextureRandom(1,4);
        ImageDrawRectangle(image,x,y,size,size,c);
    }
}

static void LoadProceduralTextures(void) {
    textureRandomState=84;
    Image concrete=GenImageColor(256,256,(Color){41,43,43,255});
    AddNoise(&concrete,1600,(Color){42,44,44,255},28);
    for(int i=0;i<42;++i) {
        Vector2 a={TextureRandom(0,256),TextureRandom(0,256)};
        Vector2 b={TextureRandom(0,256),TextureRandom(0,256)};
        ImageDrawLineV(&concrete,a,b,(Color){90,94,95,45});
    }
    concreteTexture=LoadTextureFromImage(concrete); UnloadImage(concrete);

    textureRandomState=141;
    Image stone=GenImageColor(256,256,(Color){69,74,74,255});
    for(int row=0;row<4;++row) {
        int blockHeight=64, offset=(row%2)?64:0;
        for(int column=-1;column<5;++column) {
            Color c={(unsigned char)TextureRandom(61,97),(unsigned char)TextureRandom(64,100),
                     (unsigned char)TextureRandom(64,102),255};
            Rectangle block={(float)(column*85-offset+3),(float)(row*blockHeight+3),82,61};
            ImageDrawRectangleRec(&stone,block,c);
        }
    }
    AddNoise(&stone,900,(Color){105,108,108,255},70);
    stoneTexture=LoadTextureFromImage(stone); UnloadImage(stone);

    textureRandomState=222;
    Image lava=GenImageColor(256,256,(Color){43,6,1,255});
    for(int i=0;i<120;++i) {
        int y=(int)TextureRandom(0,256), thickness=(int)TextureRandom(3,13);
        Color c={(unsigned char)TextureRandom(190,255),(unsigned char)TextureRandom(34,107),3,
                 (unsigned char)TextureRandom(100,210)};
        for(int x=0;x<256;++x) {
            int wave=(int)(sinf(x*.035f+i)*TextureRandom(2,8));
            ImageDrawRectangle(&lava,x,y+wave,2,thickness,c);
        }
    }
    lavaTexture=LoadTextureFromImage(lava); UnloadImage(lava);
    Image metal=GenImageColor(256,256,(Color){49,52,57,255});
    AddNoise(&metal,700,(Color){70,73,78,255},42);
    metalTexture=LoadTextureFromImage(metal); UnloadImage(metal);

    char assetPath[512];
    const char *applicationDirectory=GetApplicationDirectory();
    snprintf(assetPath,sizeof(assetPath),"%sassets/textures/concrete_floor.png",applicationDirectory);
    if(FileExists(assetPath)) { UnloadTexture(concreteTexture); concreteTexture=LoadTexture(assetPath); }
    snprintf(assetPath,sizeof(assetPath),"%sassets/textures/stone_wall.png",applicationDirectory);
    if(FileExists(assetPath)) { UnloadTexture(stoneTexture); stoneTexture=LoadTexture(assetPath); }
    snprintf(assetPath,sizeof(assetPath),"%sassets/textures/lava.png",applicationDirectory);
    if(FileExists(assetPath)) { UnloadTexture(lavaTexture); lavaTexture=LoadTexture(assetPath); }
    snprintf(assetPath,sizeof(assetPath),"%sassets/textures/forged_metal.png",applicationDirectory);
    if(FileExists(assetPath)) { UnloadTexture(metalTexture); metalTexture=LoadTexture(assetPath); }

    SetTextureFilter(concreteTexture,TEXTURE_FILTER_TRILINEAR);
    SetTextureFilter(stoneTexture,TEXTURE_FILTER_TRILINEAR);
    SetTextureFilter(lavaTexture,TEXTURE_FILTER_BILINEAR);
    SetTextureFilter(metalTexture,TEXTURE_FILTER_TRILINEAR);

    concreteModel=LoadModelFromMesh(GenMeshCube(1,1,1));
    stoneModel=LoadModelFromMesh(GenMeshCube(1,1,1));
    lavaModel=LoadModelFromMesh(GenMeshCube(1,1,1));
    metalModel=LoadModelFromMesh(GenMeshCube(1,1,1));
    concreteModel.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture=concreteTexture;
    stoneModel.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture=stoneTexture;
    lavaModel.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture=lavaTexture;
    metalModel.materials[0].maps[MATERIAL_MAP_DIFFUSE].texture=metalTexture;
}

static void DrawTexturedBox(Model model, Vector3 position, float width, float height, float depth) {
    DrawModelEx(model,position,(Vector3){0,1,0},0,(Vector3){width,height,depth},WHITE);
}

static bool Equal(Point a, Point b) { return a.x == b.x && a.y == b.y; }
static bool Near(Point a, Point b) { return abs(a.x-b.x) <= 1 && abs(a.y-b.y) <= 1; }

static void Shuffle(int d[4]) {
    for (int i = 3; i > 0; --i) {
        int j = GetRandomValue(0, i), t = d[i]; d[i] = d[j]; d[j] = t;
    }
}

static Point Farthest(const Maze *m, Point start) {
    bool seen[H][W] = { false };
    Point queue[W * H], best = start;
    int distance[W * H], head = 0, tail = 0, bestDistance = 0;
    queue[tail] = start; distance[tail++] = 0; seen[start.y][start.x] = true;
    while (head < tail) {
        Point current = queue[head];
        int currentDistance = distance[head++];
        if (currentDistance > bestDistance) { best = current; bestDistance = currentDistance; }
        for (int d = 0; d < 4; ++d) {
            Point next = { current.x + DX[d], current.y + DY[d] };
            if (next.x < 0 || next.x >= W || next.y < 0 || next.y >= H) continue;
            if (seen[next.y][next.x] || m->cells[next.y][next.x] != PATH) continue;
            seen[next.y][next.x] = true;
            queue[tail] = next; distance[tail++] = currentDistance + 1;
        }
    }
    return best;
}

static void GenerateMaze(Maze *m) {
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) m->cells[y][x] = WALL;
    m->start = (Point){ 1, 1 };
    Point stack[W * H]; int count = 1;
    stack[0] = m->start; m->cells[1][1] = PATH;
    while (count > 0) {
        Point current = stack[count - 1];
        int directions[4] = { 0, 1, 2, 3 }; Shuffle(directions);
        bool advanced = false;
        for (int i = 0; i < 4; ++i) {
            int d = directions[i];
            Point next = { current.x + DX[d] * 2, current.y + DY[d] * 2 };
            if (next.x <= 0 || next.x >= W - 1 || next.y <= 0 || next.y >= H - 1) continue;
            if (m->cells[next.y][next.x] != WALL) continue;
            m->cells[current.y + DY[d]][current.x + DX[d]] = PATH;
            m->cells[next.y][next.x] = PATH;
            stack[count++] = next; advanced = true; break;
        }
        if (!advanced) --count;
    }
    m->exit = Farthest(m, m->start);
    const TrapKind plan[] = {
        SPIKES, SPIKES, SPIKES, SPIKES,
        HIDDEN_SPIKES, HIDDEN_SPIKES, HIDDEN_SPIKES,
        MINE, MINE, MINE, LAVA, LAVA, LAVA,
        LASER, LASER, LASER, TRAP_WALL, TRAP_WALL,
        GUILLOTINE, GUILLOTINE, SPEAR, SPEAR, SPEAR
    };
    m->trapCount = 0;
    int laserIndex = 0;
    for (int item = 0; item < (int)(sizeof(plan)/sizeof(plan[0])); ++item) {
        TrapKind kind = plan[item];
        Point candidates[W*H]; int candidateCount = 0;
        for (int y = 1; y < H-1; ++y) for (int x = 1; x < W-1; ++x) {
            Point p = { x, y };
            if (m->cells[y][x] != PATH || Equal(p,m->start) || Equal(p,m->exit)) continue;
            if (abs(x-m->start.x)+abs(y-m->start.y) <= 3) continue;
            if (abs(x-m->exit.x)+abs(y-m->exit.y) <= 2) continue;
            bool occupied = false;
            for (int i=0; i<m->trapCount; ++i) if (Near(m->traps[i].p,p)) occupied = true;
            if (occupied) continue;
            if ((kind == TRAP_WALL || kind == SPEAR) && m->cells[y][x-1] != WALL) continue;
            if (kind == LASER && !(m->cells[y][x-1] == WALL && m->cells[y][x+1] == WALL)) continue;
            candidates[candidateCount++] = p;
        }
        if (candidateCount == 0 && kind == LASER) {
            for (int y=1;y<H-1;++y) for (int x=1;x<W-1;++x) {
                Point p={x,y}; if (m->cells[y][x] != PATH) continue;
                bool occupied=false; for(int i=0;i<m->trapCount;++i) if(Near(m->traps[i].p,p)) occupied=true;
                if (!occupied && !Equal(p,m->start) && !Equal(p,m->exit)) candidates[candidateCount++]=p;
            }
        }
        if (candidateCount > 0) {
            Point p = candidates[GetRandomValue(0,candidateCount-1)];
            m->traps[m->trapCount++] = (Trap){ p, kind, false, false, false, 0, kind==LASER ? laserIndex++%2 : 0 };
        }
    }
}

static Vector3 Center(Point p) {
    return (Vector3){ (p.x - (W - 1) * .5f) * CELL, 0, (p.y - (H - 1) * .5f) * CELL };
}

static Point ToCell(Vector3 p) {
    return (Point){ (int)roundf(p.x / CELL + (W - 1) * .5f),
                    (int)roundf(p.z / CELL + (H - 1) * .5f) };
}

static bool CanStand(const Maze *m, Vector3 p) {
    const float R = .42f;
    const float ox[9] = { 0, R, -R, 0, 0, R, R, -R, -R };
    const float oz[9] = { 0, 0, 0, R, -R, R, -R, R, -R };
    for (int i = 0; i < 9; ++i) {
        Point cell = ToCell((Vector3){ p.x + ox[i], 0, p.z + oz[i] });
        if (cell.x < 0 || cell.x >= W || cell.y < 0 || cell.y >= H) return false;
        if (m->cells[cell.y][cell.x] != PATH) return false;
    }
    return true;
}

static const char *TrapName(TrapKind kind) {
    static const char *names[] = {
        "spikes", "hidden spikes", "mine", "lava",
        "laser", "moving wall", "guillotine", "spear"
    };
    return names[kind];
}

static float Smooth01(float value) {
    value = Clamp(value, 0, 1);
    return value*value*(3-2*value);
}

static float TrapProgress(const Trap *trap) {
    float t = trap->timer;
    switch (trap->kind) {
        case SPIKES:
            if (t < .16f) return Smooth01(t/.16f);
            if (t < .71f) return 1;
            return 1-Smooth01((t-.71f)/.20f);
        case HIDDEN_SPIKES:
            if (t < .12f) return Smooth01(t/.12f);
            if (t < .67f) return 1;
            return 1-Smooth01((t-.67f)/.20f);
        case LASER:
            if (t < .12f) return Smooth01(t/.12f);
            if (t < .74f) return 1;
            return 1-Smooth01((t-.74f)/.18f);
        case TRAP_WALL:
            if (t < .11f) return Smooth01(t/.11f);
            if (t < .53f) return 1;
            return 1-Smooth01((t-.53f)/.22f);
        case GUILLOTINE:
            if (t < .20f) return 0;
            if (t < .42f) return Smooth01((t-.20f)/.22f);
            if (t < .94f) return 1;
            return 1-Smooth01((t-.94f)/.75f);
        case SPEAR:
            if (t < .10f) return Smooth01(t/.10f);
            if (t < .46f) return 1;
            return 1-Smooth01((t-.46f)/.22f);
        default: return 0;
    }
}

static void DrawWorld(const Maze *m) {
    DrawTexturedBox(concreteModel,(Vector3){0,-.08f,0},W*CELL,.12f,H*CELL);
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        if (m->cells[y][x] != WALL) continue;
        Vector3 c = Center((Point){ x, y }); c.y = 1.2f;
        DrawTexturedBox(stoneModel,c,CELL,2.4f,CELL);
        DrawCubeWires(c, CELL, 2.4f, CELL, (Color){ 39, 43, 46, 255 });
    }
    Vector3 e = Center(m->exit);
    for(int segment=0;segment<28;++segment) {
        float angle=(float)segment/28*2*PI;
        DrawSphere((Vector3){e.x+cosf(angle)*.62f,1.05f+sinf(angle)*.62f,e.z},.065f,GREEN);
    }
    DrawCubeWires((Vector3){e.x,1.05f,e.z},1.45f,1.45f,.08f,LIME);
    for (int i = 0; i < m->trapCount; ++i) {
        Trap trap = m->traps[i]; Vector3 p = Center(trap.p);
        float q = TrapProgress(&trap);
        if (trap.kind == SPIKES) {
            p.x += q*CELL*.70f;
            const float ox[5]={-.45f,.45f,0,-.45f,.45f}, oz[5]={-.45f,-.45f,0,.45f,.45f};
            for(int s=0;s<5;++s) DrawCylinder((Vector3){p.x+ox[s],.26f,p.z+oz[s]},0,.18f,.52f,10,RED);
        } else if (trap.kind == HIDDEN_SPIKES) {
            float y = -.62f + q*.62f;
            if (q > .01f) {
                const float ox[5]={-.42f,.42f,0,-.42f,.42f}, oz[5]={-.42f,-.42f,0,.42f,.42f};
                for(int s=0;s<5;++s) DrawCylinder((Vector3){p.x+ox[s],y+.29f,p.z+oz[s]},0,.17f,.58f,10,RED);
            }
        } else if (trap.kind == LASER) {
            if(trap.axis==0) p.y -= q*1.12f; else p.z += q*CELL*.72f;
            DrawCylinder((Vector3){p.x-CELL*.54f,p.y+.42f,p.z},.08f,.08f,.92f,12,DARKGRAY);
            DrawCylinder((Vector3){p.x+CELL*.54f,p.y+.42f,p.z},.08f,.08f,.92f,12,DARKGRAY);
            DrawCube((Vector3){p.x,p.y+.42f,p.z},CELL*1.06f,.07f,.07f,RED);
            BeginBlendMode(BLEND_ADDITIVE);
            DrawCube((Vector3){p.x,p.y+.42f,p.z},CELL*1.06f,.16f,.16f,(Color){255,0,25,35});
            EndBlendMode();
        } else if (trap.kind == MINE) {
            if (!trap.detonated) {
                float pulse=trap.armed ? 1+.18f*sinf(trap.timer*25) : 1;
                DrawSphere((Vector3){p.x,.24f,p.z},.32f*pulse,(Color){30,32,35,255});
                DrawCylinder((Vector3){p.x,.20f,p.z},.38f,.29f,.14f,16,(Color){55,57,60,255});
                for(int spoke=0;spoke<8;++spoke) {
                    float a=spoke*PI/4;
                    Vector3 inner={p.x+cosf(a)*.22f,.22f,p.z+sinf(a)*.22f};
                    Vector3 outer={p.x+cosf(a)*.48f,.18f,p.z+sinf(a)*.48f};
                    DrawCylinderEx(inner,outer,.035f,.06f,8,DARKGRAY);
                }
                DrawCylinder((Vector3){p.x,.52f,p.z},.09f,.07f,.22f,12,DARKGRAY);
                Color warning=trap.armed?(sinf(trap.timer*22)>0?WHITE:RED):RED;
                DrawSphere((Vector3){p.x,.64f,p.z},.075f,warning);
                BeginBlendMode(BLEND_ADDITIVE);
                DrawSphere((Vector3){p.x,.64f,p.z},.13f,Fade(RED,.32f));
                EndBlendMode();
            } else if (trap.timer < 5.22f) {
                float explosion=(trap.timer-5)/.22f;
                BeginBlendMode(BLEND_ADDITIVE);
                DrawSphere((Vector3){p.x,.42f,p.z},.35f*(1+3.2f*explosion),Fade(ORANGE,1-explosion));
                DrawSphere((Vector3){p.x,.42f,p.z},.18f*(1+2.4f*explosion),Fade(YELLOW,1-explosion));
                for(int spark=0;spark<18;++spark) {
                    float a=spark*(2*PI/18), r=explosion*(.5f+(spark%5)*.19f);
                    DrawSphere((Vector3){p.x+cosf(a)*r,.35f+explosion*(spark%4)*.20f,p.z+sinf(a)*r},
                               .035f,Fade(YELLOW,1-explosion));
                }
                EndBlendMode();
            }
        } else if (trap.kind == LAVA) {
            DrawTexturedBox(lavaModel,(Vector3){p.x,.025f,p.z},CELL*.86f,.05f,CELL*.86f);
            BeginBlendMode(BLEND_ADDITIVE);
            DrawSphere((Vector3){p.x,.16f,p.z},.68f,(Color){255,70,5,32});
            EndBlendMode();
        } else if (trap.kind == TRAP_WALL) {
            DrawTexturedBox(lavaModel,(Vector3){p.x,.02f,p.z},CELL*.88f,.04f,CELL*.88f);
            if(q>.01f) DrawTexturedBox(stoneModel,(Vector3){p.x-CELL*.95f+q*CELL*.95f,.76f,p.z},.34f,1.42f,CELL*.92f);
        } else if (trap.kind == GUILLOTINE) {
            bool alongX = (m->cells[trap.p.y-1][trap.p.x]==PATH)+(m->cells[trap.p.y+1][trap.p.x]==PATH) >=
                          (m->cells[trap.p.y][trap.p.x-1]==PATH)+(m->cells[trap.p.y][trap.p.x+1]==PATH);
            float bladeY=4.2f-q*3.69f;
            float rotation=alongX?0:90;
            if(q>.001f) {
                Vector3 size=alongX?(Vector3){1.38f,.48f,.08f}:(Vector3){.08f,.48f,1.38f};
                DrawModelEx(metalModel,(Vector3){p.x,bladeY,p.z},(Vector3){0,1,0},rotation,size,WHITE);
                DrawCylinder((Vector3){p.x,bladeY-.38f,p.z},0,.45f,.34f,12,(Color){185,190,193,255});
            }
        } else if (trap.kind == SPEAR) {
            DrawTexturedBox(metalModel,(Vector3){p.x-CELL*.92f,.92f,p.z},.18f,.62f,.62f);
            DrawCylinderEx((Vector3){p.x-CELL*.82f,.92f,p.z},(Vector3){p.x-CELL*.62f,.92f,p.z},
                           .13f,.10f,12,DARKGRAY);
            if(q>.01f) {
                float x=p.x-CELL*.88f+q*CELL*.88f;
                DrawCylinderEx((Vector3){x-.78f,.92f,p.z},(Vector3){x+.47f,.92f,p.z},.052f,.052f,16,(Color){70,73,78,255});
                DrawCylinderEx((Vector3){x+.47f,.92f,p.z},(Vector3){x+.83f,.92f,p.z},.15f,0,16,(Color){205,210,215,255});
                DrawCylinderEx((Vector3){x+.38f,.92f,p.z},(Vector3){x+.48f,.92f,p.z},.18f,.15f,16,DARKGRAY);
            }
        }
    }
}

int main(void) {
    SetConfigFlags(FLAG_MSAA_4X_HINT | FLAG_WINDOW_RESIZABLE);
    InitWindow(1280, 720, "MazeEscape - Windows");
    SetTargetFPS(60); DisableCursor(); LoadProceduralTextures(); SetRandomSeed((unsigned int)time(NULL));
    Maze maze; GenerateMaze(&maze);
    Vector3 start = Center(maze.start);
    Camera3D camera = { { start.x, 1.15f, start.z }, { start.x, 1.15f, start.z - 1 },
                        { 0, 1, 0 }, 72, CAMERA_PERSPECTIVE };
    float yaw = 0, pitch = 0, velocityY = 0;
    State state = PLAYING; const char *cause = "";

    while (!WindowShouldClose()) {
        float dt = fminf(GetFrameTime(), .05f);
        if (IsKeyPressed(KEY_F11) ||
            (IsKeyDown(KEY_LEFT_ALT) && IsKeyPressed(KEY_ENTER)) ||
            (IsKeyDown(KEY_RIGHT_ALT) && IsKeyPressed(KEY_ENTER))) {
            ToggleFullscreen();
        }
        if (IsKeyPressed(KEY_R)) {
            GenerateMaze(&maze); start = Center(maze.start);
            camera.position = (Vector3){ start.x, 1.15f, start.z };
            yaw = pitch = velocityY = 0; state = PLAYING; DisableCursor();
        }
        if (IsKeyPressed(KEY_ESCAPE)) { if (IsCursorHidden()) EnableCursor(); else DisableCursor(); }
        if (state == PLAYING) {
            Vector2 mouse = GetMouseDelta();
            yaw -= mouse.x * .0025f; pitch = Clamp(pitch - mouse.y * .0022f, -.85f, .85f);
            Vector3 forward = { -sinf(yaw), 0, -cosf(yaw) };
            Vector3 right = { cosf(yaw), 0, -sinf(yaw) }, move = { 0 };
            if (IsKeyDown(KEY_LEFT)) yaw += 2.25f*dt;
            if (IsKeyDown(KEY_RIGHT)) yaw -= 2.25f*dt;
            if (IsKeyDown(KEY_W)) move = Vector3Add(move, forward);
            if (IsKeyDown(KEY_S)) move = Vector3Subtract(move, forward);
            if (IsKeyDown(KEY_D)) move = Vector3Add(move, right);
            if (IsKeyDown(KEY_A)) move = Vector3Subtract(move, right);
            if (Vector3LengthSqr(move) > .01f) {
                move = Vector3Scale(Vector3Normalize(move), 3.55f * dt);
                Vector3 next = camera.position; next.x += move.x;
                if (CanStand(&maze, next)) camera.position.x = next.x;
                next = camera.position; next.z += move.z;
                if (CanStand(&maze, next)) camera.position.z = next.z;
            }
            if (IsKeyPressed(KEY_SPACE) && fabsf(camera.position.y - 1.15f) < .02f) velocityY = 5.2f;
            velocityY -= 13.5f * dt; camera.position.y += velocityY * dt;
            if (camera.position.y < 1.15f) { camera.position.y = 1.15f; velocityY = 0; }
            camera.target = Vector3Add(camera.position, (Vector3){
                -sinf(yaw) * cosf(pitch), sinf(pitch), -cosf(yaw) * cosf(pitch) });
            if (Equal(ToCell(camera.position), maze.exit)) state = WON;
            bool airborne = camera.position.y > 1.5f;
            for (int i = 0; i < maze.trapCount && state == PLAYING; ++i) {
                Trap *trap = &maze.traps[i]; Vector3 p = Center(trap->p);
                float distance = Vector2Distance((Vector2){ camera.position.x, camera.position.z },
                                                 (Vector2){ p.x, p.z });
                if (!trap->triggered && trap->kind != MINE && trap->kind != LAVA && distance < 3.15f) {
                    trap->triggered = true; trap->timer = 0;
                }
                if (trap->triggered && trap->kind != MINE) trap->timer += dt;
                if (trap->kind == MINE && !trap->armed && !trap->detonated && distance < .72f) {
                    trap->armed = true; trap->timer = 0;
                }
                if (trap->armed && !trap->detonated) {
                    trap->timer += dt;
                    if (trap->timer >= 5) trap->detonated = true;
                } else if (trap->detonated) trap->timer += dt;

                float q=TrapProgress(trap);
                Vector3 hp=p;
                if(trap->kind==SPIKES) hp.x += q*CELL*.70f;
                if(trap->kind==LASER) { if(trap->axis==0) hp.y-=q*1.12f; else hp.z+=q*CELL*.72f; }
                if(trap->kind==TRAP_WALL) hp.x += -CELL*.95f+q*CELL*.95f;
                float localX=fabsf(camera.position.x-hp.x), localZ=fabsf(camera.position.z-hp.z);
                bool lethal=false;
                if(trap->kind==SPIKES) lethal=!airborne &&
                    Vector2Distance((Vector2){camera.position.x,camera.position.z},(Vector2){hp.x,hp.z})<.48f;
                if(trap->kind==HIDDEN_SPIKES) lethal=trap->triggered && q>.70f && !airborne && distance<.50f;
                if(trap->kind==LAVA) lethal=!airborne && distance<.54f;
                if(trap->kind==LASER) {
                    float beamHeight=hp.y+.42f, bodyBottom=fmaxf(0,camera.position.y-1.15f), bodyTop=camera.position.y+.05f;
                    lethal=localX<CELL*.53f && localZ<.36f && beamHeight>bodyBottom+.12f && beamHeight<bodyTop;
                }
                if(trap->kind==MINE) lethal=trap->detonated && trap->timer<5.06f && !airborne && distance<1.45f;
                if(trap->kind==TRAP_WALL) lethal=trap->triggered && !airborne && localX<.55f && localZ<.82f;
                if(trap->kind==GUILLOTINE && trap->triggered) {
                    float bladeY=4.2f-q*3.69f, bottom=camera.position.y-1.15f, top=camera.position.y+.18f;
                    bool alongX=(maze.cells[trap->p.y-1][trap->p.x]==PATH)+(maze.cells[trap->p.y+1][trap->p.x]==PATH) >=
                                (maze.cells[trap->p.y][trap->p.x-1]==PATH)+(maze.cells[trap->p.y][trap->p.x+1]==PATH);
                    bool reaches=alongX ? localX<.72f&&localZ<.24f : localX<.24f&&localZ<.72f;
                    lethal=reaches&&bladeY>bottom+.22f&&bladeY<top;
                }
                if(trap->kind==SPEAR && trap->triggered) {
                    float sx=p.x-CELL*.88f+q*CELL*.88f;
                    lethal=fabsf(camera.position.x-sx)<.82f&&fabsf(camera.position.z-p.z)<.18f&&
                           .92f>camera.position.y-1.15f+.2f&&.92f<camera.position.y+.1f;
                }
                if (lethal) { cause = TrapName(trap->kind); state = LOST; }
            }
        }
        BeginDrawing(); ClearBackground(BLACK); BeginMode3D(camera); DrawWorld(&maze); EndMode3D();
        int sw=GetScreenWidth(), sh=GetScreenHeight();
        DrawRectangleGradientH(0,0,sw/5,sh,(Color){0,0,0,190},BLANK);
        DrawRectangleGradientH(sw-sw/5,0,sw/5,sh,BLANK,(Color){0,0,0,190});
        DrawRectangleGradientV(0,0,sw,sh/6,(Color){0,0,0,170},BLANK);
        DrawRectangleGradientV(0,sh-sh/6,sw,sh/6,BLANK,(Color){0,0,0,180});
        DrawRectangle(14, 14, 500, 100, Fade(BLACK, .72f));
        DrawText("WASD: move   Mouse: look   SPACE: jump", 28, 26, 20, RAYWHITE);
        DrawText("R: new maze   ESC: release/capture mouse", 28, 56, 18, LIGHTGRAY);
        DrawText("F11 / Alt+Enter: fullscreen", 28, 82, 18, LIGHTGRAY);
        DrawText("+", GetScreenWidth()/2 - 6, GetScreenHeight()/2 - 12, 24, WHITE);
        if (state != PLAYING) {
            DrawRectangle(0, 0, GetScreenWidth(), GetScreenHeight(), Fade(BLACK, .68f));
            const char *title = state == WON ? "ESCAPED!" : "GAME OVER";
            int size = 64; DrawText(title, (GetScreenWidth()-MeasureText(title,size))/2, 250, size,
                                    state == WON ? LIME : RED);
            if (state == LOST) {
                char message[96]; snprintf(message, sizeof(message), "Killed by %s", cause);
                DrawText(message, (GetScreenWidth()-MeasureText(message,26))/2, 330, 26, RAYWHITE);
            }
            const char *restart = "Press R to generate a new maze";
            DrawText(restart, (GetScreenWidth()-MeasureText(restart,24))/2, 390, 24, LIGHTGRAY);
        }
        EndDrawing();
    }
    UnloadModel(concreteModel); UnloadModel(stoneModel); UnloadModel(lavaModel); UnloadModel(metalModel);
    UnloadTexture(concreteTexture); UnloadTexture(stoneTexture); UnloadTexture(lavaTexture); UnloadTexture(metalTexture);
    CloseWindow();
    return 0;
}
