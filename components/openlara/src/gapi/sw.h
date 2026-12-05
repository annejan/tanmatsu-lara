#ifndef H_GAPI_SW
#define H_GAPI_SW

#include "core.h"

#define PROFILE_MARKER(title)
#define PROFILE_LABEL(id, name, label)
#define PROFILE_TIMING(time)

//#define DITHER_FILTER

#if defined(_OS_LINUX) || defined(_OS_TNS) || defined(_OS_TANMATSU)
    #define COLOR_16
#endif

#ifdef COLOR_16
    #if defined(_OS_LINUX) || defined(_OS_TNS) || defined(_OS_TANMATSU)
        #define COLOR_FMT_565
        #define CONV_COLOR(r,g,b) (((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3))
    #else
        #define COLOR_FMT_555
        #define CONV_COLOR(r,g,b) (((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3))
    #endif
#else 
    #define COLOR_FMT_888
    #define CONV_COLOR(r,g,b) ((r << 16) | (g << 8) | b)
#endif

#define SW_MAX_DIST  (20.0f * 1024.0f)
#define SW_FOG_START (12.0f * 1024.0f)

namespace GAPI {

    using namespace Core;

    typedef ::Vertex Vertex;

    #ifdef COLOR_16
        typedef uint16 ColorSW;
    #else
        typedef uint32 ColorSW;
    #endif
    typedef uint16 DepthSW;

    uint8   *swLightmap;
    uint8   swLightmapNone[32 * 256];
    uint8   swLightmapShade[32 * 256];
    ColorSW *swPalette;
    ColorSW swPaletteColor[256];
    ColorSW swPaletteWater[256];
    ColorSW swPaletteGray[256];
    uint8   swGradient[256];
    Tile8   *curTile;

    uint8 ambient;
    int32 lightsCount;

    struct LightSW {
        uint32 intensity;
        vec3   pos;
        float  radius;
    } lights[MAX_LIGHTS], lightsRel[MAX_LIGHTS];

// Shader
    struct Shader {
        void init(Pass pass, int type, int *def, int defCount) {}
        void deinit() {}
        void bind() {}
        void setParam(UniformType uType, const vec4  &value, int count = 1) {}
        void setParam(UniformType uType, const mat4  &value, int count = 1) {}
    };

// Texture
    struct Texture {
        uint8      *memory;
        int        width, height, origWidth, origHeight;
        TexFormat  fmt;
        uint32     opt;

        Texture(int width, int height, int depth, uint32 opt) : memory(0), width(width), height(height), origWidth(width), origHeight(height), fmt(FMT_RGBA), opt(opt) {}

        void init(void *data) {
            ASSERT((opt & OPT_PROXY) == 0);

            opt &= ~(OPT_CUBEMAP | OPT_MIPMAPS);

            memory = new uint8[width * height * 4];
            if (data) {
                update(data);
            }
        }

        void deinit() {
            if (memory) {
                delete[] memory;
            }
        }

        void generateMipMap() {}

        void update(void *data) {
            memcpy(memory, data, width * height * 4);
        }

        void bind(int sampler) {
            Core::active.textures[sampler] = this;

            if (!this || (opt & OPT_PROXY)) return;
            ASSERT(memory);

            curTile = NULL;
        }

        void bindTileIndices(Tile8 *tile) {
            curTile = (Tile8*)tile;
        }

        void unbind(int sampler) {}

        void setFilterQuality(int value) {
            if (value > Settings::LOW)
                opt &= ~OPT_NEAREST;
            else
                opt |= OPT_NEAREST;
        }
    };

// Mesh
    struct Mesh {
        Index        *iBuffer;
        GAPI::Vertex *vBuffer;

        int          iCount;
        int          vCount;
        bool         dynamic;

        Mesh(bool dynamic) : iBuffer(NULL), vBuffer(NULL), dynamic(dynamic) {}

        void init(Index *indices, int iCount, ::Vertex *vertices, int vCount, int aCount) {
            this->iCount  = iCount;
            this->vCount  = vCount;

            iBuffer = new Index[iCount];
            vBuffer = new Vertex[vCount];

            update(indices, iCount, vertices, vCount);
        }

        void deinit() {
            delete[] iBuffer;
            delete[] vBuffer;
        }

        void update(Index *indices, int iCount, ::Vertex *vertices, int vCount) {
            if (indices) {
                memcpy(iBuffer, indices, iCount * sizeof(indices[0]));
            }

            if (vertices) {
                memcpy(vBuffer, vertices, vCount * sizeof(vertices[0]));
            }
        }

        void bind(const MeshRange &range) const {}

        void initNextRange(MeshRange &range, int &aIndex) const {
            range.aIndex = -1;
        }
    };


    int cullMode, blendMode;

    ColorSW *swColor;
    DepthSW *swDepth;
    short4  swClipRect;
    bool    swDepthTest  = true;
    bool    swDepthWrite = true;

    // Depth is interpolated in 17.15 fixed point. With 16 fraction bits a depth
    // near 1.0 does not fit an int32, and the difference across an edge that
    // spans more than half the range overflows.
    #define SW_DEPTH_SHIFT 15

    // x is 16.16 screen x, y the screen row, z 17.15 depth and l 16.16 light.
    // w, u and v are 1/w, u/w and v/w for perspective-correct texturing. They
    // are floats: in integers the small 1/w loses its slope to rounding, and
    // the texture drifts by several texels.
    struct VertexSW {
        int32 x, y, z;
        float w, u, v;
        int32 l;

        inline VertexSW operator + (const VertexSW &p) const {
            VertexSW ret;
            ret.x = x + p.x;
            ret.y = y;
            ret.z = z + p.z;
            ret.w = w + p.w;
            ret.u = u + p.u;
            ret.v = v + p.v;
            ret.l = l + p.l;
            return ret;
        }

        inline VertexSW operator - (const VertexSW &p) const {
            VertexSW ret;
            ret.x = x - p.x;
            ret.y = y;
            ret.z = z - p.z;
            ret.w = w - p.w;
            ret.u = u - p.u;
            ret.v = v - p.v;
            ret.l = l - p.l;
            return ret;
        }

        inline VertexSW operator * (const int32 s) const {
            VertexSW ret;
            float fs = float(s);
            ret.x = x * s;
            ret.y = y;
            ret.z = z * s;
            ret.w = w * fs;
            ret.u = u * fs;
            ret.v = v * fs;
            ret.l = l * s;
            return ret;
        }

        inline VertexSW operator / (const int32 s) const {
            VertexSW ret;
            float r = 1.0f / float(s);
            ret.x = x / s;
            ret.y = y;
            ret.z = z / s;
            ret.w = w * r;
            ret.u = u * r;
            ret.v = v * r;
            ret.l = l / s;
            return ret;
        }
    };

    Array<VertexSW> swVertices;
    Array<Index>    swIndices;
    Array<int32>    swTriangles;
    Array<int32>    swQuads;

    void init() {
        LOG("Renderer : %s\n", "Software");
        LOG("Version  : %s\n", "0.1");
        swDepth = NULL;
        swDepthTest  = true;
        swDepthWrite = true;
    }

    void deinit() {
        delete[] swDepth;
        swDepth = NULL;
        swVertices.clear();
        swIndices.clear();
        swTriangles.clear();
        swQuads.clear();
    }

    void resize() {
        delete[] swDepth;
        swDepth = new DepthSW[Core::width * Core::height];
        memset(swDepth, 0xFF, Core::width * Core::height * sizeof(DepthSW));
    }

    inline mat4::ProjRange getProjRange() {
        return mat4::PROJ_ZERO_POS;
    }

    mat4 ortho(float l, float r, float b, float t, float znear, float zfar) {
        mat4 m;
        m.ortho(getProjRange(), l, r, b, t, znear, zfar);
        return m;
    }

    mat4 perspective(float fov, float aspect, float znear, float zfar, float eye) {
        mat4 m;
        m.perspective(getProjRange(), fov, aspect, znear, zfar, eye);
        return m;
    }

    bool beginFrame() {
        return true;
    }

    void endFrame() {}

    void resetState() {}

    void bindTarget(Texture *texture, int face) {}

    void discardTarget(bool color, bool depth) {}

    void copyTarget(Texture *dst, int xOffset, int yOffset, int x, int y, int width, int height) {}

    void setVSync(bool enable) {}

    void waitVBlank() {}

    void clear(bool color, bool depth) {
        if (color) {
            memset(swColor, 0x00, Core::width * Core::height * sizeof(ColorSW));
        }

        if (depth && swDepth) {
            memset(swDepth, 0xFF, Core::width * Core::height * sizeof(DepthSW));
        }
    }

    void setClearColor(const vec4 &color) {}

    void setViewport(const short4 &v) {}

    void setScissor(const short4 &s) {
        swClipRect.x = s.x;
        swClipRect.y = Core::active.viewport.w - (s.y + s.w);
        swClipRect.z = s.x + s.z;
        swClipRect.w = Core::active.viewport.w - s.y;
    }

    void setDepthTest(bool enable) {
        swDepthTest = enable;
    }

    void setDepthWrite(bool enable) {
        swDepthWrite = enable;
    }

    void setColorWrite(bool r, bool g, bool b, bool a) {}

    void setAlphaTest(bool enable) {}

    void setCullMode(int rsMask) {}

    void setBlendMode(int rsMask) {}

    void setViewProj(const mat4 &mView, const mat4 &mProj) {}

    void updateLights(vec4 *lightPos, vec4 *lightColor, int count) {
        ambient = clamp(int32(active.material.y * 255), 0, 255);

        lightsCount = 0;
        for (int i = 0; i < count; i++) {
            if (lightColor[i].w >= 1.0f) {
                continue;
            }
            LightSW &light = lights[lightsCount++];
            vec4 &c = lightColor[i];
            light.intensity = uint32(((c.x + c.y + c.z) / 3.0f) * 255.0f);
            light.pos    = lightPos[i].xyz();
            light.radius = lightColor[i].w;
        }
    }

    void setFog(const vec4 &params) {}

    bool checkBackface(const VertexSW *a, const VertexSW *b, const VertexSW *c) {
        return ((b->x - a->x) >> 16) * (c->y - a->y) -
               ((c->x - a->x) >> 16) * (b->y - a->y) <= 0;
    }

    inline void sortVertices(VertexSW *&t, VertexSW *&m, VertexSW *&b) {
        if (t->y > m->y) swap(t, m);
        if (t->y > b->y) swap(t, b);
        if (m->y > b->y) swap(m, b);
    }

    inline void sortVertices(VertexSW *&t, VertexSW *&m, VertexSW *&b, VertexSW *&o) {
        if (t->y > m->y) swap(t, m);
        if (o->y > b->y) swap(o, b);
        if (t->y > o->y) swap(t, o);
        if (m->y > b->y) swap(m, b);
        if (m->y > o->y) swap(m, o);
    }

    inline void step(VertexSW &v, const VertexSW &d) {
        v.w += d.w;
        v.u += d.u;
        v.v += d.v;
        v.l += d.l;
    }

    inline void step(VertexSW &v, const VertexSW &d, int32 count) {
        float fc = float(count);
        v.w += d.w * fc;
        v.u += d.u * fc;
        v.v += d.v * fc;
        v.l += d.l * count;
    }

    // https://www.flipcode.com/archives/Texturing_As_In_Unreal.shtml
    const int uvDither[8] = {
        32768, 16384,           0, 49152,   // (xx yy) for (y & 1 == 0)
        49152,     0,       32768, 16384    // (xx yy) for (y & 1 == 1)
    };

    // Texture coordinates are perspective correct: a vertex carries u/w, v/w and
    // 1/w, which are linear on screen. The true u and v are worked out every
    // SW_SPAN pixels and stepped linearly in between, which costs one divide per
    // span instead of one per pixel.
    #define SW_SPAN_SHIFT 4
    #define SW_SPAN       (1 << SW_SPAN_SHIFT)

    // u and v in 16.16 texels at a point of a span
    inline void spanUV(const VertexSW &S, float &u, float &v) {
        float k = 65536.0f / S.w;
        u = S.u * k;
        v = S.v * k;
    }

    // 1/n for the length of a span, instead of an integer divide per line
    const float swSpanRcp[SW_SPAN + 1] = {
        0.0f, 1.0f, 1.0f / 2, 1.0f / 3, 1.0f / 4, 1.0f / 5, 1.0f / 6, 1.0f / 7, 1.0f / 8,
        1.0f / 9, 1.0f / 10, 1.0f / 11, 1.0f / 12, 1.0f / 13, 1.0f / 14, 1.0f / 15, 1.0f / 16
    };

    // One variant per depth state, so the inner loop does not check flags per pixel
    template <bool TEST, bool WRITE>
    void drawLine(const VertexSW &L, const VertexSW &R, int32 y) {
        int32 x1 = L.x >> 16;
        int32 x2 = R.x >> 16;

        int32 f = x2 - x1;
        if (f == 0) return;

        VertexSW dS = (R - L) / f;
        VertexSW S  = L;

        if (x1 < swClipRect.x) {
            x1 = swClipRect.x - x1;
            S.z += dS.z * x1;
            step(S, dS, x1);
            x1 = swClipRect.x;
        }
        if (x2 > swClipRect.z) x2 = swClipRect.z;
        if (x1 >= x2) return;

        int32 i = y * Core::width;

    #ifdef DITHER_FILTER
        const int *dithY = uvDither + ((y & 1) * 4);
    #endif

        int32 z = S.z, l = S.l;
        float fu, fv;
        spanUV(S, fu, fv);

        int x   = i + x1;
        int end = i + x2;
        while (x < end) {
            int32 n = end - x;
            if (n > SW_SPAN) n = SW_SPAN;

            // u and v at the end of this span; each span starts from exact values,
            // so stepping errors do not add up along the line
            float fn = float(n);
            S.u += dS.u * fn;
            S.v += dS.v * fn;
            S.w += dS.w * fn;
            float fu2, fv2;
            spanUV(S, fu2, fv2);
            int32 u  = int32(fu);
            int32 v  = int32(fv);
            int32 du = int32((fu2 - fu) * swSpanRcp[n]);
            int32 dv = int32((fv2 - fv) * swSpanRcp[n]);

            for (int spanEnd = x + n; x < spanEnd; x++) {
                // Depth of this pixel, before stepping to the next one. Vertex depth
                // is in [0, 0xFFFF << SW_DEPTH_SHIFT], and truncating interpolation
                // stays between the ends of a span, so no clamp is needed.
                uint32 zp = uint32(z) >> SW_DEPTH_SHIFT;

                if (!TEST || zp <= swDepth[x]) { // GL_LEQUAL
                #ifdef DITHER_FILTER
                    const int *dithX = dithY + (x & 1);
                    uint32 tu = (uint32(u + dithX[0]) >> 16) & 0xFF;
                    uint32 tv = (uint32(v + dithX[2]) >> 16) & 0xFF;
                #else
                    // Masked, so rounding at a polygon edge cannot read outside the tile
                    uint32 tu = (uint32(u) >> 16) & 0xFF;
                    uint32 tv = (uint32(v) >> 16) & 0xFF;
                #endif

                    uint8 index = curTile->index[(tv << 8) + tu];

                    if (index != 0) { // colour 0 is transparent, like an alpha test
                        index = swLightmap[((l >> (16 + 3)) << 8) + index];

                        swColor[x] = swPalette[index];
                        if (WRITE) {
                            swDepth[x] = DepthSW(zp);
                        }
                    }
                }

                z += dS.z;
                l += dS.l;
                u += du;
                v += dv;
            }

            fu = fu2;
            fv = fv2;
        }
    }

    template <bool TEST, bool WRITE>
    void drawPartT(const VertexSW &a, const VertexSW &b, const VertexSW &c, const VertexSW &d) {
        VertexSW L, R, dL, dR;
        int32 minY, maxY;

        int32 f = c.y - a.y;
        dL = (c - a) / f;
        dR = (d - b) / f;

        L = a;
        R = b;

        minY = a.y;
        maxY = c.y;

        if (maxY < swClipRect.y || minY >= swClipRect.w) return;

        if (minY < swClipRect.y) {
            minY = swClipRect.y - minY;
            L.x += dL.x * minY;
            L.z += dL.z * minY;
            R.x += dR.x * minY;
            R.z += dR.z * minY;
            step(L, dL, minY);
            step(R, dR, minY);
            minY = swClipRect.y;
        }

        if (maxY > swClipRect.w) maxY = swClipRect.w;

        for (int y = minY; y < maxY; y++) {
            drawLine<TEST, WRITE>(L, R, y);
            L.x += dL.x;
            L.z += dL.z;
            R.x += dR.x;
            R.z += dR.z;
            step(L, dL);
            step(R, dR);
        }
    }

    void drawPart(const VertexSW &a, const VertexSW &b, const VertexSW &c, const VertexSW &d) {
        const bool test  = swDepthTest  && swDepth;
        const bool write = swDepthWrite && swDepth;
        if (test) {
            if (write) drawPartT<true,  true >(a, b, c, d);
            else       drawPartT<true,  false>(a, b, c, d);
        } else {
            if (write) drawPartT<false, true >(a, b, c, d);
            else       drawPartT<false, false>(a, b, c, d);
        }
    }

    void drawTriangle(Index *indices) {
    /*
             t
            /\ <----- top triangle
         m /__\/ n
           \  /\
             \  \ <-- bottom triangle
               \ \
                 \\
                   \
                    b
    */
        VertexSW _n;
        VertexSW *t = swVertices.items + indices[0];
        VertexSW *m = swVertices.items + indices[1];
        VertexSW *b = swVertices.items + indices[2];
        VertexSW *n = &_n;

        if (checkBackface(t, m, b))
            return;

        int32 cx1 = swClipRect.x << 16;
        int32 cx2 = swClipRect.z << 16;

        if (t->x < cx1 && m->x < cx1 && b->x < cx1)
            return;

        if (t->x > cx2 && m->x > cx2 && b->x > cx2)
            return;

        sortVertices(t, m, b);

        if (b->y < swClipRect.y || t->y > swClipRect.w)
            return;

        *n = ((*b - *t) / (b->y - t->y) * (m->y - t->y)) + *t;
        n->y = m->y;

        if (m->x > n->x) {
            swap(m, n);
        }

        if (m->y != t->y) drawPart(*t, *t, *m, *n);
        if (m->y != b->y) drawPart(*m, *n, *b, *b);
    }

    void drawQuad(Index *indices) {
    /*
             t
            /\ <----- top triangle
         m /__\/ n
           \  /\
            \   \ <-- quad
           p \/__\ o
             /\  / 
               \/ <-- bottom triangle
               b
    */
        VertexSW _n;
        VertexSW _p;
        VertexSW *t = swVertices.items + indices[0];
        VertexSW *m = swVertices.items + indices[1];
        VertexSW *b = swVertices.items + indices[2];
        VertexSW *o = swVertices.items + indices[3];
        VertexSW *n = &_n;
        VertexSW *p = &_p;

        if (checkBackface(t, m, b))
            return;

        int32 cx1 = swClipRect.x << 16;
        int32 cx2 = swClipRect.z << 16;

        if (t->x < cx1 && m->x < cx1 && o->x < cx1 && b->x < cx1)
            return;

        if (t->x > cx2 && m->x > cx2 && o->x > cx2 && b->x > cx2)
            return;

        sortVertices(t, m, b, o);

        if (b->y < swClipRect.y || t->y > swClipRect.w)
            return;

        if (checkBackface(t, b, m) == checkBackface(t, b, o)) {

            VertexSW d = (*b - *t) / (b->y - t->y);

            *n = *t + d * (m->y - t->y);
            *p = *t + d * (o->y - t->y);

            n->y = m->y;
            p->y = o->y;

        } else {

            if (o->y != t->y) {
                *n = *t + ((*o - *t) / (o->y - t->y) * (m->y - t->y));
                n->y = m->y;
            }

            if (m->y != b->y) {
                *p = *b + ((*m - *b) / (m->y - b->y) * (o->y - b->y));
                p->y = o->y;
            }

        }

        if (o->y != t->y && m->x > n->x) swap(m, n);
        if (m->y != b->y && p->x > o->x) swap(p, o);

        if (t->y != m->y) drawPart(*t, *t, *m, *n);
        if (m->y != o->y) drawPart(*m, *n, *p, *o);
        if (o->y != b->y) drawPart(*p, *o, *b, *b);
    }

    void applyLighting(VertexSW &result, const Vertex &vertex, float depth) {
        vec3 coord  = vec3(float(vertex.coord.x), float(vertex.coord.y), float(vertex.coord.z));
        vec3 normal = vec3(float(vertex.normal.x), float(vertex.normal.y), float(vertex.normal.z)).normal();
        float lighting = 0.0f;
        for (int i = 0; i < lightsCount; i++) {
            LightSW &light = lightsRel[i];
            vec3 dir = (light.pos - coord) * light.radius;
            float att = dir.length2();
            float lum = normal.dot(dir / sqrtf(att));
            lighting += (max(0.0f, lum) * max(0.0f, 1.0f - att)) * light.intensity;
        }

        lighting += result.l;

        depth -= SW_FOG_START;
        if (depth > 0.0f) {
            lighting *= clamp(1.0f - depth / (SW_MAX_DIST - SW_FOG_START), 0.0f, 1.0f);
        }

        result.l = (255 - min(255, int32(lighting))) << 16;
    }

    // A vertex in clip space with its interpolated attributes, before the
    // perspective divide
    struct ClipVertexSW {
        vec4  c;
        int32 u, v, l;
    };

    // Screen coordinates must stay inside a guard band. x is 16.16, so an edge
    // delta must fit an int32; y is a plain integer and has more room.
    #define SW_GUARD_X 8192.0f
    #define SW_GUARD_Y 16384.0f
    #define SW_CLIP_MAX 16

    inline int32 emitVertex(const ClipVertexSW &cv, bool colored) {
        float iw = 1.0f / cv.c.w;
        VertexSW result;
        // Clipping keeps these inside the band; the clamp only catches rounding
        result.x = int32(clamp(cv.c.x * iw, -SW_GUARD_X, SW_GUARD_X)) << 16;
        result.y = int32(clamp(cv.c.y * iw, -SW_GUARD_Y, SW_GUARD_Y));
        result.z = int32(uint32(clamp(cv.c.z * iw, 0.0f, 1.0f) * 65535.0f) << SW_DEPTH_SHIFT);
        result.l = cv.l;
        if (colored) {
            // A flat colour index: a constant 1/w keeps it exact
            result.w = 1.0f;
            result.u = float(cv.u) * (1.0f / 65536.0f);
            result.v = 0.0f;
        } else {
            float k  = iw * (1.0f / 65536.0f);
            result.w = iw;
            result.u = float(cv.u) * k;
            result.v = float(cv.v) * k;
        }
        return swVertices.push(result);
    }

    inline ClipVertexSW lerpClip(const ClipVertexSW &a, const ClipVertexSW &b, float t) {
        ClipVertexSW r;
        r.c = a.c + (b.c - a.c) * t;
        r.u = a.u + int32(float(b.u - a.u) * t);
        r.v = a.v + int32(float(b.v - a.v) * t);
        r.l = a.l + int32(float(b.l - a.l) * t);
        return r;
    }

    // Distance of a clip-space point to one of the clip planes; >= 0 is inside
    enum { SW_PLANE_NEAR, SW_PLANE_LEFT, SW_PLANE_RIGHT, SW_PLANE_TOP, SW_PLANE_BOTTOM, SW_PLANE_COUNT };

    inline float planeDistance(const vec4 &c, int plane) {
        switch (plane) {
            case SW_PLANE_NEAR   : return c.z;                  // z_ndc * w, 0 at the near plane
            case SW_PLANE_LEFT   : return c.x + SW_GUARD_X * c.w;
            case SW_PLANE_RIGHT  : return SW_GUARD_X * c.w - c.x;
            case SW_PLANE_TOP    : return c.y + SW_GUARD_Y * c.w;
            default              : return SW_GUARD_Y * c.w - c.y;
        }
    }

    // Sutherland-Hodgman against one plane. Returns the new corner count, or 0
    // when nothing is left (or, for a badly twisted quad, there is no room).
    int clipPolygon(const ClipVertexSW *in, int n, ClipVertexSW *out, int plane) {
        int m = 0;
        for (int k = 0; k < n; k++) {
            const ClipVertexSW &a = in[k];
            const ClipVertexSW &b = in[(k + 1) % n];
            float da = planeDistance(a.c, plane);
            float db = planeDistance(b.c, plane);
            if (da >= 0.0f) {
                if (m == SW_CLIP_MAX) return 0;
                out[m++] = a;
            }
            if ((da >= 0.0f) != (db >= 0.0f)) {
                if (m == SW_CLIP_MAX) return 0;
                out[m] = lerpClip(a, b, da / (da - db));
                if (plane == SW_PLANE_NEAR) out[m].c.z = 0.0f;  // exactly on the plane, despite rounding
                m++;
            }
        }
        return m;
    }

    bool transform(const Index *indices, const Vertex *vertices, int iStart, int iCount, int vStart) {
        swVertices.reset();
        swIndices.reset();
        swTriangles.reset();
        swQuads.reset();

        mat4 swMatrix;
        // Identity on z: the projection already gives z in [0, 1] (PROJ_ZERO_POS),
        // and a [0, 1] viewport would squeeze it into [0.5, 1], half the depth range.
        swMatrix.viewport(0.0f, (float)Core::height, (float)Core::width, -(float)Core::height, -1.0f, 1.0f);
        swMatrix = swMatrix * mViewProj * mModel;

        const bool colored = vertices[vStart + indices[iStart]].color.w == 142;

        int i = 0;
        while (i < iCount) {
            // The loader splits a quad into two triangles with indices 012 023.
            // The second 0 and 2 are skipped, to make it a quad again.
            const bool isTriangle = vertices[vStart + indices[iStart + i]].normal.w == 1;
            const int  count      = isTriangle ? 3 : 4;
            const int  stride     = isTriangle ? 3 : 6;
            if (i + stride > iCount) break;
            const int  pick[4]    = { i, i + 1, i + 2, i + 5 };
            i += stride;

            // Position first, so that a primitive that is thrown away costs no lighting
            ClipVertexSW prim[4];
            bool tooFar = false;
            int  inside = 0;
            for (int k = 0; k < count; k++) {
                const Vertex &vertex = vertices[vStart + indices[iStart + pick[k]]];
                prim[k].c = swMatrix * vec4(vertex.coord.x, vertex.coord.y, vertex.coord.z, 1.0f);
                if (prim[k].c.w > SW_MAX_DIST) {
                    tooFar = true;
                    break;
                }
                if (prim[k].c.z >= 0.0f) inside++;
            }
            if (tooFar || inside == 0) {
                continue;
            }

            for (int k = 0; k < count; k++) {
                const Vertex &vertex = vertices[vStart + indices[iStart + pick[k]]];
                ClipVertexSW &cv = prim[k];
                if (colored) {
                    cv.u = vertex.color.x << 16;
                    cv.v = 0;
                } else {
                    cv.u = vertex.texCoord.x << 16;
                    cv.v = vertex.texCoord.y << 16;
                }
                // Light the original corners; a clipped corner gets a blend of them
                VertexSW lit;
                lit.l = ((vertex.light.x * ambient) >> 8);
                applyLighting(lit, vertex, cv.c.w);
                cv.l = lit.l;
            }

            // Which planes cut it. The near plane first: after it every w is
            // positive, so the guard band planes mean what they say.
            uint32 cut = (inside != count) ? (1 << SW_PLANE_NEAR) : 0;
            for (int plane = SW_PLANE_LEFT; plane < SW_PLANE_COUNT; plane++) {
                for (int k = 0; k < count; k++) {
                    // Corners behind the near plane are cut away anyway
                    if (prim[k].c.z >= 0.0f && planeDistance(prim[k].c, plane) < 0.0f) {
                        cut |= 1 << plane;
                        break;
                    }
                }
            }

            if (!cut) {
                for (int k = 0; k < count; k++) {
                    swIndices.push(emitVertex(prim[k], colored));
                }
                if (isTriangle) {
                    swTriangles.push(swIndices.length - 3);
                } else {
                    swQuads.push(swIndices.length - 4);
                }
                continue;
            }

            // Cut it off at the planes instead of dropping it, or clamping corners
            // and bending its edges. A triangle cut by the near plane has up to
            // four corners, a quad up to six (if it is not flat). Drawn as a fan.
            ClipVertexSW bufA[SW_CLIP_MAX], bufB[SW_CLIP_MAX];
            ClipVertexSW *poly = bufA, *next = bufB;
            int n = count;
            for (int k = 0; k < count; k++) poly[k] = prim[k];

            for (int plane = SW_PLANE_NEAR; plane < SW_PLANE_COUNT && n >= 3; plane++) {
                if (plane != SW_PLANE_NEAR) {
                    // The near cut can push new corners out of the band
                    bool out = false;
                    for (int k = 0; k < n && !out; k++) {
                        out = planeDistance(poly[k].c, plane) < 0.0f;
                    }
                    if (!out) continue;
                } else if (!(cut & (1 << SW_PLANE_NEAR))) {
                    continue;
                }
                n = clipPolygon(poly, n, next, plane);
                swap(poly, next);
            }
            if (n < 3) {
                continue;
            }

            int base = swVertices.length;
            for (int k = 0; k < n; k++) {
                emitVertex(poly[k], colored);
            }
            for (int k = 1; k + 1 < n; k++) {
                swIndices.push(base);
                swIndices.push(base + k);
                swIndices.push(base + k + 1);
                swTriangles.push(swIndices.length - 3);
            }
        }

        return colored;
    }

    void transformLights() {
        memcpy(lightsRel, lights, sizeof(LightSW) * lightsCount);

        mat4 mModelInv = mModel.inverseOrtho();
        for (int i = 0; i < lightsCount; i++) {
            lightsRel[i].pos = mModelInv * lights[i].pos;
        }
    }

    void DIP(Mesh *mesh, const MeshRange &range) {
        if (curTile == NULL) {
            //uint32 *tex = (uint32*)Core::active.textures[0]->memory; // TODO
            return;
        }

        transformLights();

        bool colored = transform(mesh->iBuffer, mesh->vBuffer, range.iStart, range.iCount, range.vStart);

        Tile8 *oldTile = curTile;

        if (colored) {
            curTile = (Tile8*)swGradient;
        }

        for (int i = 0; i < swQuads.length; i++) {
            drawQuad(&swIndices[swQuads[i]]);
        }

        for (int i = 0; i < swTriangles.length; i++) {
            drawTriangle(&swIndices[swTriangles[i]]);
        }

        curTile = oldTile;
    }

    void initPalette(Color24 *palette, uint8 *lightmap) {
        for (uint32 i = 0; i < 256; i++) {
            const Color24 &p = palette[i];
            swPaletteColor[i] = CONV_COLOR(p.r, p.g, p.b);
            swPaletteWater[i] = CONV_COLOR((uint32(p.r) * 150) >> 8, (uint32(p.g) * 230) >> 8, (uint32(p.b) * 230) >> 8);
            swPaletteGray[i]  = CONV_COLOR((i * 57) >> 8, (i * 29) >> 8, (i * 112) >> 8);
            swGradient[i]     = i;
        }

        for (uint32 i = 0; i < 256 * 32; i++) {
            swLightmapNone[i]  = i % 256;
            swLightmapShade[i] = lightmap[i];
        }

        swLightmap = swLightmapShade;
        swPalette  = swPaletteColor;
    }

    void setPalette(ColorSW *palette) {
        swPalette = palette;
    }

    void setShading(bool enabled) {
        swLightmap = enabled ? swLightmapShade : swLightmapNone;
    }

    vec4 copyPixel(int x, int y) {
        return vec4(0.0f); // TODO: read from framebuffer
    }
}

#endif
