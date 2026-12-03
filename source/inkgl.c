// SPDX-License-Identifier: AGPL-3.0-or-later
// inkdraw.h by the GPU. Each stroke's coverage is drawn first into a mask
// (one channel, the largest of its capsules: GL_MAX), and from there goes
// to its tile in its color. Many strokes share a mask texture, each in a cell of
// its own, so a tile with a thousand strokes takes a few draws and not a thousand.
#ifdef KAI_GPU

#include <GLES3/gl3.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "brush.h"
#include "gfx.h"
#include "gfx_gl.h"
#include "inkdraw.h"
#include "inktext.h"
#include "pixel.h"

#define ATLAS 2048
#define CAPSULE_FLOATS 13               // Place in the mask 2, in the picture 2, ends 4, radii 2, units 2, shading 1.
#define CELL_FLOATS 8                   // Place in the picture 2, in the mask 2, color 3, kind 1.
#define CAPSULE_VERTICES_FLUSH 120000   // A batch this long is drawn: about 5 MB.
#define CELLS_MAX 2048
#define UPLOADS_MAX 64                  // Texts' coverage waiting for the mask.

struct InkTile {
    GLuint texture;
};

typedef struct {
    float *data;
    int count, capacity;  // Floats.
} Vertices;

typedef struct {
    int x0, y0, x1, y1;  // Pixels, the last ones not included.
} Cell;

typedef struct {
    GLuint texture, framebuffer;
    int w, h;
} Mask;

static const char *const CAPSULE_VERTEX =
    "#version 300 es\n"
    "precision highp float;\n"
    "layout(location = 0) in vec2 place;\n"
    "layout(location = 1) in vec2 pixel;\n"
    "layout(location = 2) in vec4 ends;\n"
    "layout(location = 3) in vec2 radii;\n"
    "layout(location = 4) in vec2 unit;\n"
    "layout(location = 5) in float shading;\n"
    "uniform vec2 size;\n"
    "out vec2 v_pixel; out vec2 v_unit; flat out vec4 v_ends; flat out vec2 v_radii; flat out float v_shading;\n"
    "void main() {\n"
    "    v_pixel = pixel; v_ends = ends; v_radii = radii; v_unit = unit; v_shading = shading;\n"
    "    gl_Position = vec4(place / size * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";

// inkcpu.c's maskCapsule, with brush.c's brushGrain and brushSoft.
static const char *const CAPSULE_FRAGMENT =
    "#version 300 es\n"
    "precision highp float;\n"
    "precision highp int;\n"
    "in vec2 v_pixel; in vec2 v_unit; flat in vec4 v_ends; flat in vec2 v_radii; flat in float v_shading;\n"
    "out vec4 out_color;\n"
    "uint hash(ivec2 i) {\n"
    "    uint h = uint(i.x) * 0x8DA6B343u ^ uint(i.y) * 0xD8163841u;\n"
    "    h ^= h >> 13; h *= 0x5BD1E995u; h ^= h >> 15; return h;\n"
    "}\n"
    "float lattice(ivec2 i) { return float(hash(i) & 0xFFFFu) / 65535.0; }\n"
    "float grain(vec2 u) {\n"
    "    vec2 g = u / 48.0, f0 = floor(g), f = g - f0; ivec2 i = ivec2(f0);\n"
    "    f = f * f * (3.0 - 2.0 * f);\n"
    "    float a = mix(lattice(i), lattice(i + ivec2(1, 0)), f.x);\n"
    "    float b = mix(lattice(i + ivec2(0, 1)), lattice(i + ivec2(1, 1)), f.x);\n"
    "    return 0.45 + 0.55 * mix(a, b, f.y);\n"
    "}\n"
    "void main() {\n"
    "    vec2 d = v_pixel - v_ends.xy, e = v_ends.zw - v_ends.xy;\n"
    "    float t = clamp(dot(d, e) / max(dot(e, e), 1e-6), 0.0, 1.0);\n"
    "    float reach = v_radii.x + (v_radii.y - v_radii.x) * t + 0.5, dist = length(d - t * e);\n"
    "    float c = clamp(reach - dist, 0.0, 1.0);\n"
    "    if (v_shading > 1.5) { float k = clamp((reach - dist) / max(reach, 1e-6), 0.0, 1.0); c = k * k * (3.0 - 2.0 * k); }\n"
    "    else if (v_shading > 0.5) c *= grain(v_unit);\n"
    "    out_color = vec4(c);\n"
    "}\n";

static const char *const CELL_VERTEX =
    "#version 300 es\n"
    "precision highp float;\n"
    "layout(location = 0) in vec2 place;\n"
    "layout(location = 1) in vec2 texel;\n"
    "layout(location = 2) in vec4 color;\n"
    "uniform vec2 size;\n"
    "uniform float flip;\n"  // -1: on the screen, whose rows go up.
    "out vec2 v_texel; flat out vec4 v_color;\n"
    "void main() {\n"
    "    v_texel = texel; v_color = color;\n"
    "    vec2 n = place / size * 2.0 - 1.0;\n"
    "    gl_Position = vec4(n.x, n.y * flip, 0.0, 1.0);\n"
    "}\n";

static const char *const CELL_FRAGMENT =
    "#version 300 es\n"
    "precision highp float;\n"
    "in vec2 v_texel; flat in vec4 v_color;\n"
    "uniform highp sampler2D mask;\n"
    "out vec4 out_color;\n"
    "void main() {\n"
    "    float m = texelFetch(mask, ivec2(v_texel), 0).r;\n"
    "    if (v_color.a > 1.5) out_color = vec4(1.0 - m * (1.0 - v_color.rgb), 1.0);\n"  // To multiply with.
    "    else out_color = vec4(v_color.rgb, m * v_color.a);\n"
    "}\n";

// A layer under opacity: what was under it (a copy of the tile) back over it, at 1 - alpha (inkview.h).
static const char *const COPY_VERTEX =
    "#version 300 es\n"
    "void main() {\n"
    "    vec2 p = vec2(float((gl_VertexID & 1) << 2) - 1.0, float((gl_VertexID & 2) << 1) - 1.0);\n"
    "    gl_Position = vec4(p, 0.0, 1.0);\n"
    "}\n";

static const char *const COPY_FRAGMENT =
    "#version 300 es\n"
    "precision highp float;\n"
    "uniform highp sampler2D under;\n"
    "out vec4 out_color;\n"
    "void main() {\n"
    "    out_color = texelFetch(under, ivec2(gl_FragCoord.xy), 0);\n"
    "}\n";

static bool g_ready, g_failed;
static GLuint g_copy, g_vao_empty, g_under;
static GLuint g_capsules, g_cells, g_vao_capsules, g_vao_cells, g_vbo, g_tile_framebuffer;
static GLint g_capsule_size, g_cell_size, g_cell_flip;
static Mask g_atlas, g_screen;
static Vertices g_capsule_data, g_cell_data;
static InkKind g_cell_kinds[CELLS_MAX];
static int g_cell_count, g_shelf_x, g_shelf_y, g_shelf_h;

// A text's coverage, made by the CPU (inktext.c, as inkcpu.c's), to put in its cell of the mask.
typedef struct {
    int x, y, w, h;
    uint8_t *pixels;
} Upload;
static Upload g_uploads[UPLOADS_MAX];
static int g_upload_count;

// --- Setting up ---

static GLuint compile(GLenum type, const char *source)
{
    GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, NULL);
    glCompileShader(shader);
    GLint ok = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
    return ok ? shader : 0;
}

static GLuint makeProgram(const char *vertex, const char *fragment)
{
    GLuint vs = compile(GL_VERTEX_SHADER, vertex), fs = compile(GL_FRAGMENT_SHADER, fragment);
    GLuint program = vs && fs ? glCreateProgram() : 0;
    GLint linked = 0;
    if (program) {
        glAttachShader(program, vs);
        glAttachShader(program, fs);
        glLinkProgram(program);
        glGetProgramiv(program, GL_LINK_STATUS, &linked);
    }
    glDeleteShader(vs);
    glDeleteShader(fs);
    if (program && !linked) {
        glDeleteProgram(program);
        program = 0;
    }
    return program;
}

static GLuint makeVao(const int *sizes, int count)
{
    GLuint vao;
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    int total = 0, offset = 0;
    for (int i = 0; i < count; i++)
        total += sizes[i];
    for (int i = 0; i < count; offset += sizes[i++]) {
        glVertexAttribPointer((GLuint)i, sizes[i], GL_FLOAT, GL_FALSE, total * (GLsizei)sizeof(float),
                              (void *)(uintptr_t)((size_t)offset * sizeof(float)));
        glEnableVertexAttribArray((GLuint)i);
    }
    return vao;
}

static GLuint makeTexture(GLenum format, int w, int h, GLint filter)
{
    GLuint texture;
    glGenTextures(1, &texture);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexStorage2D(GL_TEXTURE_2D, 1, format, w, h);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return texture;
}

static void freeMask(Mask *m)
{
    glDeleteTextures(1, &m->texture);
    glDeleteFramebuffers(1, &m->framebuffer);
    *m = (Mask){0};
}

static bool makeMask(Mask *m, int w, int h)
{
    freeMask(m);
    m->texture = makeTexture(GL_R8, w, h, GL_NEAREST);
    m->w = w, m->h = h;
    glGenFramebuffers(1, &m->framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, m->framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m->texture, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE)
        return true;
    freeMask(m);
    return false;
}

static bool setup(void)
{
    g_capsules = makeProgram(CAPSULE_VERTEX, CAPSULE_FRAGMENT);
    g_cells = makeProgram(CELL_VERTEX, CELL_FRAGMENT);
    g_copy = makeProgram(COPY_VERTEX, COPY_FRAGMENT);
    if (!g_capsules || !g_cells || !g_copy)
        return false;
    glUseProgram(g_copy);
    glUniform1i(glGetUniformLocation(g_copy, "under"), 0);
    glGenVertexArrays(1, &g_vao_empty);
    g_under = makeTexture(GL_RGBA8, TILE_PIXELS, TILE_PIXELS, GL_NEAREST);
    g_capsule_size = glGetUniformLocation(g_capsules, "size");
    g_cell_size = glGetUniformLocation(g_cells, "size");
    g_cell_flip = glGetUniformLocation(g_cells, "flip");
    glUseProgram(g_cells);
    glUniform1i(glGetUniformLocation(g_cells, "mask"), 0);
    glGenBuffers(1, &g_vbo);
    static const int CAPSULE_SIZES[6] = {2, 2, 4, 2, 2, 1}, CELL_SIZES[3] = {2, 2, 4};
    g_vao_capsules = makeVao(CAPSULE_SIZES, 6);
    g_vao_cells = makeVao(CELL_SIZES, 3);
    glGenFramebuffers(1, &g_tile_framebuffer);
    return makeMask(&g_atlas, ATLAS, ATLAS);
}

bool inkDrawInit(void)
{
    if (g_ready || g_failed)
        return g_ready;
    gfxFlush();
    g_ready = setup();
    g_failed = !g_ready;
    gfxGlRestore();
    return g_ready;
}

void inkDrawExit(void)
{
    if (!g_ready)
        return;
    freeMask(&g_atlas);
    freeMask(&g_screen);
    glDeleteFramebuffers(1, &g_tile_framebuffer);
    glDeleteVertexArrays(1, &g_vao_capsules);
    glDeleteVertexArrays(1, &g_vao_cells);
    glDeleteBuffers(1, &g_vbo);
    glDeleteProgram(g_capsules);
    glDeleteProgram(g_cells);
    glDeleteProgram(g_copy);
    glDeleteVertexArrays(1, &g_vao_empty);
    glDeleteTextures(1, &g_under);
    free(g_capsule_data.data);
    free(g_cell_data.data);
    g_capsule_data = g_cell_data = (Vertices){0};
    g_ready = false;
}

// --- The batch ---

static float *roomFor(Vertices *v, int floats)
{
    if (v->count + floats > v->capacity) {
        int capacity = v->capacity ? v->capacity * 2 : 65536;
        while (capacity < v->count + floats)
            capacity *= 2;
        float *data = realloc(v->data, (size_t)capacity * sizeof(float));
        if (!data)
            return NULL;
        v->data = data;
        v->capacity = capacity;
    }
    float *out = v->data + v->count;
    v->count += floats;
    return out;
}

static const float CORNERS[6][2] = {{0, 0}, {1, 0}, {0, 1}, {1, 0}, {1, 1}, {0, 1}};

// The capsule a-b (pixels: x, y, r) where it's inside cell; dx, dy from the picture to the mask.
typedef struct {
    InkView view;  // The picture's: its pixels' place on the page, for the pencil's grain.
    float shading;  // inkview.h's inkShading.
} Shading;

static bool addCapsule(const float a[3], const float b[3], const Cell *cell, int dx, int dy, const Shading *s)
{
    float x0 = fmaxf(floorf(fminf(a[0] - a[2], b[0] - b[2])) - 1, (float)cell->x0);
    float y0 = fmaxf(floorf(fminf(a[1] - a[2], b[1] - b[2])) - 1, (float)cell->y0);
    float x1 = fminf(ceilf(fmaxf(a[0] + a[2], b[0] + b[2])) + 1, (float)cell->x1);
    float y1 = fminf(ceilf(fmaxf(a[1] + a[2], b[1] + b[2])) + 1, (float)cell->y1);
    if (x1 <= x0 || y1 <= y0)
        return true;
    float *out = roomFor(&g_capsule_data, 6 * CAPSULE_FLOATS);
    for (int i = 0; out && i < 6; i++, out += CAPSULE_FLOATS) {
        float x = x0 + (x1 - x0) * CORNERS[i][0], y = y0 + (y1 - y0) * CORNERS[i][1];
        const float v[CAPSULE_FLOATS] = {x + (float)dx, y + (float)dy, x, y, a[0], a[1], b[0], b[1], a[2], b[2],
                                         x / s->view.scale + s->view.ox, y / s->view.scale + s->view.oy, s->shading};
        memcpy(out, v, sizeof(v));
    }
    return out != NULL;
}

static void toPixels(InkView v, const InkPoint *p, float out[3])
{
    out[0] = ((float)p->x - v.ox) * v.scale;
    out[1] = ((float)p->y - v.oy) * v.scale;
    out[2] = (float)p->r * v.scale;
}

// A stroke's capsules; by pairs: each two points are a piece on their own (the paper).
static bool addCapsules(InkView view, InkKind kind, const InkPoint *points, int count, bool pairs, const Cell *cell,
                        int dx, int dy)
{
    float a[3], b[3];
    bool ok = true;
    const Shading s = {view, (float)inkShading(kind)};
    if (count == 1) {
        toPixels(view, points, a);
        return addCapsule(a, a, cell, dx, dy, &s);
    }
    for (int i = 0; ok && i + 1 < count; i += pairs ? 2 : 1) {
        toPixels(view, &points[i], a);
        toPixels(view, &points[i + 1], b);
        ok = addCapsule(a, b, cell, dx, dy, &s);
    }
    return ok;
}

static bool addCell(const Cell *cell, int dx, int dy, InkKind kind, uint32_t color)
{
    float *out = roomFor(&g_cell_data, 6 * CELL_FLOATS);
    for (int i = 0; out && i < 6; i++, out += CELL_FLOATS) {
        float x = (float)(cell->x0 + (cell->x1 - cell->x0) * (int)CORNERS[i][0]);
        float y = (float)(cell->y0 + (cell->y1 - cell->y0) * (int)CORNERS[i][1]);
        const float v[CELL_FLOATS] = {x, y, x + (float)dx, y + (float)dy, (float)(color >> 16 & 0xFF) / 255.0f,
                                      (float)(color >> 8 & 0xFF) / 255.0f, (float)(color & 0xFF) / 255.0f,
                                      kind == INK_HIGHLIGHTER ? 2.0f : kind == INK_MARKER ? BRUSH_MARKER_ALPHA : 1.0f};
        memcpy(out, v, sizeof(v));
    }
    if (out)
        g_cell_kinds[g_cell_count++] = kind;
    return out != NULL;
}

// Uploads into one buffer, orphaned each time: the GPU may still be reading the last one.
static void upload(const Vertices *v)
{
    glBindBuffer(GL_ARRAY_BUFFER, g_vbo);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)v->count * sizeof(float)), v->data, GL_STREAM_DRAW);
}

static void drawCapsules(const Mask *mask, const Cell *clear)
{
    glBindFramebuffer(GL_FRAMEBUFFER, mask->framebuffer);
    glViewport(0, 0, mask->w, mask->h);
    glEnable(GL_SCISSOR_TEST);
    glScissor(clear->x0, clear->y0, clear->x1 - clear->x0, clear->y1 - clear->y0);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);
    glEnable(GL_BLEND);
    glBlendEquation(GL_MAX);
    glUseProgram(g_capsules);
    glUniform2f(g_capsule_size, (float)mask->w, (float)mask->h);
    glBindVertexArray(g_vao_capsules);
    upload(&g_capsule_data);
    glDrawArrays(GL_TRIANGLES, 0, g_capsule_data.count / CAPSULE_FLOATS);
    glDisable(GL_SCISSOR_TEST);
    glBlendEquation(GL_FUNC_ADD);
}

static void blendFor(InkKind kind)
{
    if (kind == INK_HIGHLIGHTER)
        glBlendFuncSeparate(GL_DST_COLOR, GL_ZERO, GL_ZERO, GL_ONE);
    else
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ZERO, GL_ONE);
}

// The cells onto the framebuffer bound, w x h pixels.
static void drawCells(const Mask *mask, int w, int h, float flip)
{
    glEnable(GL_BLEND);
    glUseProgram(g_cells);
    glUniform2f(g_cell_size, (float)w, (float)h);
    glUniform1f(g_cell_flip, flip);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, mask->texture);
    glBindVertexArray(g_vao_cells);
    upload(&g_cell_data);
    for (int first = 0; first < g_cell_count;) {  // Runs of the same kind.
        int last = first + 1;
        while (last < g_cell_count && g_cell_kinds[last] == g_cell_kinds[first])
            last++;
        blendFor(g_cell_kinds[first]);
        glDrawArrays(GL_TRIANGLES, first * 6, (last - first) * 6);
        first = last;
    }
}

static void emptyBatch(void)
{
    for (int i = 0; i < g_upload_count; i++)
        free(g_uploads[i].pixels);
    g_upload_count = 0;
    g_capsule_data.count = g_cell_data.count = 0;
    g_cell_count = g_shelf_x = g_shelf_y = g_shelf_h = 0;
}

// The texts' coverage into their cells, after the mask was cleared and its capsules drawn.
static void uploadTexts(const Mask *mask)
{
    if (g_upload_count == 0)
        return;
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, mask->texture);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    for (int i = 0; i < g_upload_count; i++) {
        const Upload *u = &g_uploads[i];
        glTexSubImage2D(GL_TEXTURE_2D, 0, u->x, u->y, u->w, u->h, GL_RED, GL_UNSIGNED_BYTE, u->pixels);
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
}

static void flushTile(const InkTile *t)
{
    if (g_cell_count > 0) {
        int used = g_shelf_y + g_shelf_h;
        drawCapsules(&g_atlas, &(Cell){0, 0, ATLAS, used < ATLAS ? used : ATLAS});
        uploadTexts(&g_atlas);
        glBindFramebuffer(GL_FRAMEBUFFER, g_tile_framebuffer);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->texture, 0);
        glViewport(0, 0, TILE_PIXELS, TILE_PIXELS);
        drawCells(&g_atlas, TILE_PIXELS, TILE_PIXELS, 1.0f);
    }
    emptyBatch();
}

// A place of w x h in the mask. False if it's full.
static bool placeCell(int w, int h, int *x, int *y)
{
    if (g_shelf_x + w > ATLAS) {
        g_shelf_y += g_shelf_h;
        g_shelf_x = g_shelf_h = 0;
    }
    if (g_shelf_y + h > ATLAS || g_cell_count >= CELLS_MAX)
        return false;
    *x = g_shelf_x, *y = g_shelf_y;
    g_shelf_x += w;
    g_shelf_h = h > g_shelf_h ? h : g_shelf_h;
    return true;
}

// The pixels of a w x h picture that a box touches.
static Cell cellOf(InkBox box, InkView v, int w, int h)
{
    float x0 = floorf(((float)box.x0 - v.ox) * v.scale) - 1, y0 = floorf(((float)box.y0 - v.oy) * v.scale) - 1;
    float x1 = ceilf(((float)box.x1 - v.ox) * v.scale) + 1, y1 = ceilf(((float)box.y1 - v.oy) * v.scale) + 1;
    return (Cell){(int)fmaxf(x0, 0), (int)fmaxf(y0, 0), (int)fminf(x1, (float)w), (int)fminf(y1, (float)h)};
}

static bool addStroke(const InkTile *t, InkView view, InkKind kind, uint32_t color, const InkPoint *points, int count,
                      bool pairs, InkBox box)
{
    Cell cell = cellOf(box, view, TILE_PIXELS, TILE_PIXELS);
    if (cell.x1 <= cell.x0 || cell.y1 <= cell.y0)
        return true;
    int x, y, w = cell.x1 - cell.x0, h = cell.y1 - cell.y0;
    if (g_capsule_data.count / CAPSULE_FLOATS >= CAPSULE_VERTICES_FLUSH || !placeCell(w, h, &x, &y)) {
        flushTile(t);
        placeCell(w, h, &x, &y);  // A cell is never larger than the empty mask.
    }
    return addCapsules(view, kind, points, count, pairs, &cell, x - cell.x0, y - cell.y0) &&
           addCell(&cell, x - cell.x0, y - cell.y0, kind, color);
}

// A text: its coverage by the CPU, in a cell of its own.
// A text's or a pixel item's coverage, made by the CPU as both renderers make it.
static void itemMask(uint8_t *mask, int w, int h, InkView view, const InkItem *item, InkBox *box)
{
    if (item->kind == INK_PIXELS)
        inkPixelsMask(mask, w, h, view, item, box);
    else
        inkTextMask(mask, w, h, view, item, box);
}

static bool addText(const InkTile *t, InkView view, const InkItem *item)
{
    Cell cell = cellOf(item->box, view, TILE_PIXELS, TILE_PIXELS);
    if (cell.x1 <= cell.x0 || cell.y1 <= cell.y0)
        return true;
    int x, y, w = cell.x1 - cell.x0, h = cell.y1 - cell.y0;
    if (g_upload_count >= UPLOADS_MAX || !placeCell(w, h, &x, &y)) {
        flushTile(t);
        placeCell(w, h, &x, &y);
    }
    uint8_t *pixels = calloc((size_t)w * h, 1);
    if (!pixels)
        return false;
    InkBox box;
    InkView shifted = {view.ox + (float)cell.x0 / view.scale, view.oy + (float)cell.y0 / view.scale, view.scale};
    itemMask(pixels, w, h, shifted, item, &box);
    g_uploads[g_upload_count++] = (Upload){x, y, w, h, pixels};
    return addCell(&cell, x - cell.x0, y - cell.y0, INK_PEN, item->color);
}

// --- Tiles ---

InkTile *inkTileNew(void)
{
    InkTile *t = inkDrawInit() ? calloc(1, sizeof(*t)) : NULL;
    if (!t)
        return NULL;
    gfxFlush();
    while (glGetError() != GL_NO_ERROR) {
    }
    t->texture = makeTexture(GL_RGBA8, TILE_PIXELS, TILE_PIXELS, GL_LINEAR);
    bool ok = glGetError() == GL_NO_ERROR;
    gfxGlRestore();
    if (ok)
        return t;
    inkTileFree(t);
    return NULL;
}

void inkTileFree(InkTile *t)
{
    glDeleteTextures(1, &t->texture);
    free(t);
}

static bool addPaper(const InkTile *t, InkView view, const Page *page)
{
    glBindFramebuffer(GL_FRAMEBUFFER, g_tile_framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->texture, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        return false;
    glClearColor(1, 1, 1, 1);  // PAPER_COLOR.
    glClear(GL_COLOR_BUFFER_BIT);
    InkPoint *points = malloc(PAPER_POINTS_MAX * sizeof(*points));
    if (!points)
        return true;  // Without its lines.
    uint32_t color;
    int n = paperPoints(page, inkViewBox(view, TILE_PIXELS, TILE_PIXELS), points, PAPER_POINTS_MAX, &color);
    bool ok = n == 0 || addStroke(t, view, INK_PEN, color, points, n, true, inkBoxOf(points, n));
    free(points);
    return ok;
}

static bool addItem(const InkTile *t, InkView view, const InkItem *item)
{
    return item->kind == INK_TEXT || item->kind == INK_PIXELS
               ? addText(t, view, item)
               : addStroke(t, view, item->kind, item->color, item->points, item->count, false, item->box);
}

// What the tile has now, kept to mix the next layer with.
static void keepUnder(const InkTile *t)
{
    flushTile(t);
    glBindFramebuffer(GL_FRAMEBUFFER, g_tile_framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->texture, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_under);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, TILE_PIXELS, TILE_PIXELS);
}

// The layer drawn since keepUnder, mixed with what was under it: under * (1 - alpha) + tile * alpha.
static void fadeOver(const InkTile *t, unsigned alpha)
{
    flushTile(t);
    glBindFramebuffer(GL_FRAMEBUFFER, g_tile_framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->texture, 0);
    glViewport(0, 0, TILE_PIXELS, TILE_PIXELS);
    glEnable(GL_BLEND);
    glBlendColor(0, 0, 0, (float)alpha / 255.0f);
    glBlendFuncSeparate(GL_ONE_MINUS_CONSTANT_ALPHA, GL_CONSTANT_ALPHA, GL_ZERO, GL_ONE);
    glUseProgram(g_copy);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_under);
    glBindVertexArray(g_vao_empty);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

// Layer by layer, bottom first; one under opacity drawn over a copy of what's under it, then mixed.
static bool addLayers(const InkTile *t, InkView view, const Page *page, InkBox shown)
{
    bool ok = true;
    for (int k = 0; ok && k < page->layers.count; k++) {
        const Layer *l = &page->layers.at[k];
        if (l->hidden || l->opacity == 0 || !inkLayerHasItems(page, k, shown))
            continue;
        if (l->opacity < 100)
            keepUnder(t);
        for (int i = 0; ok && i < page->item_count; i++) {
            const InkItem *item = &page->items[i];
            if (item->layer == l->id && pageShows(item) && inkBoxMeets(item->box, shown))
                ok = addItem(t, view, item);
        }
        if (l->opacity < 100)
            fadeOver(t, inkLayerAlpha(l->opacity));
    }
    return ok;
}

bool inkTileRender(InkTile *t, InkView view, const Page *page, int64_t from_item)
{
    if (!inkDrawInit())
        return false;
    gfxFlush();
    emptyBatch();
    bool ok = from_item > 0 || addPaper(t, view, page);
    InkBox shown = inkViewBox(view, TILE_PIXELS, TILE_PIXELS);
    if (ok && from_item <= 0)
        ok = addLayers(t, view, page, shown);
    for (int i = 0; ok && from_item > 0 && i < page->item_count; i++) {
        const InkItem *item = &page->items[i];
        if (item->id >= from_item && pageDrawn(page, item) && inkBoxMeets(item->box, shown))
            ok = addItem(t, view, item);
    }
    flushTile(t);
    gfxGlRestore();
    return ok;
}

void inkTileShow(const InkTile *t, float x, float y, float w, float h)
{
    gfxGlDrawTexture(t->texture, x, y, w, h);
}

bool inkTileRead(const InkTile *t, uint32_t *out)
{
    glBindFramebuffer(GL_FRAMEBUFFER, g_tile_framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, t->texture, 0);
    glReadPixels(0, 0, TILE_PIXELS, TILE_PIXELS, GL_RGBA, GL_UNSIGNED_BYTE, out);
    gfxGlRestore();
    return glGetError() == GL_NO_ERROR;
}

// --- On the screen: the stroke being drawn, an item being moved ---

// The screen's mask, as big as the screen. False if there's none.
static bool screenMask(int w, int h)
{
    return (g_screen.w == w && g_screen.h == h) || makeMask(&g_screen, w, h);
}

// The batch's cells onto the screen, within gfx.h's clip (px: screen pixels per framebuffer pixel).
static void drawOnScreen(const Cell *cell, int w, int h, float px, const float clip[4])
{
    drawCapsules(&g_screen, cell);
    uploadTexts(&g_screen);
    gfxGlBindScreen();
    glEnable(GL_SCISSOR_TEST);  // The screen's rows go up.
    glScissor((int)(clip[0] * px), h - (int)(clip[3] * px), (int)((clip[2] - clip[0]) * px),
              (int)((clip[3] - clip[1]) * px));
    drawCells(&g_screen, w, h, -1.0f);
    glDisable(GL_SCISSOR_TEST);
}

void inkItemShow(InkView view, const InkItem *item)
{
    int w, h;
    float clip[4];
    if (item->kind != INK_TEXT && item->kind != INK_PIXELS) {
        inkStrokeShow(view, item->kind, item->color, item->points, item->count);
        return;
    }
    if (!inkDrawInit())
        return;
    gfxFlush();
    gfxGlScreen(&w, &h, clip);
    float px = (float)h / GFX_FB_HEIGHT;
    InkView screen = {view.ox, view.oy, view.scale * px};
    Cell cell = cellOf(item->box, screen, w, h);
    emptyBatch();
    uint8_t *pixels = cell.x1 > cell.x0 && cell.y1 > cell.y0 && screenMask(w, h)
                          ? calloc((size_t)(cell.x1 - cell.x0) * (cell.y1 - cell.y0), 1)
                          : NULL;
    if (pixels) {
        InkBox box;
        InkView shifted = {screen.ox + (float)cell.x0 / screen.scale, screen.oy + (float)cell.y0 / screen.scale,
                           screen.scale};
        itemMask(pixels, cell.x1 - cell.x0, cell.y1 - cell.y0, shifted, item, &box);
        g_uploads[g_upload_count++] = (Upload){cell.x0, cell.y0, cell.x1 - cell.x0, cell.y1 - cell.y0, pixels};
        if (addCell(&cell, 0, 0, INK_PEN, item->color))
            drawOnScreen(&cell, w, h, px, clip);
    }
    emptyBatch();
    gfxGlRestore();
}

void inkStrokeShow(InkView view, InkKind kind, uint32_t color, const InkPoint *points, int count)
{
    int w, h;
    float clip[4];
    if (count < 1 || !inkDrawInit())
        return;
    gfxFlush();
    gfxGlScreen(&w, &h, clip);
    float px = (float)h / GFX_FB_HEIGHT;
    InkView screen = {view.ox, view.oy, view.scale * px};
    Cell cell = cellOf(inkBoxOf(points, count), screen, w, h);
    bool ok = cell.x1 > cell.x0 && cell.y1 > cell.y0 && screenMask(w, h);
    emptyBatch();
    if (ok && addCapsules(screen, kind, points, count, false, &cell, 0, 0) && addCell(&cell, 0, 0, kind, color))
        drawOnScreen(&cell, w, h, px, clip);
    emptyBatch();
    gfxGlRestore();
}

#endif
