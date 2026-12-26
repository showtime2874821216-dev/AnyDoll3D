/* inspect_pack_components.c: dump Union-Find connected components of a Robin CharPack. */
#include "body.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t uf_find(uint32_t *p, uint32_t x)
{
    while (p[x] != x) { p[x] = p[p[x]]; x = p[x]; }
    return x;
}

static const void *attr_data(const BodyPack *pk, int m, const char *nm, uint32_t dom, uint32_t ty, uint32_t c)
{
    const BodyAttr *a = body_find_attr(pk, m, nm);
    return (a && a->domain == dom && a->type == ty && a->comps == c) ? (const void *)(pk->attr_data + a->offset) : NULL;
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "robin.pack";
    BodyPack pk; char err[256] = {0};
    if (body_load(&pk, path, err, sizeof err)) {
        fprintf(stderr, "load failed: %s\n", err);
        return 1;
    }
    printf("{\n  \"meshes\": [\n");
    for (uint32_t m = 0; m < pk.n_meshes; m++) {
        const BodyMesh *me = &pk.meshes[m];
        uint32_t np = me->n_points;
        uint32_t *par = (uint32_t *)malloc((size_t)np * sizeof(uint32_t));
        if (!par) return 1;
        for (uint32_t i = 0; i < np; i++) par[i] = i;
        for (uint32_t t = 0; t < me->n_tris; t++) {
            uint32_t p0 = pk.vt_point[me->vert0 + pk.tris[(me->tri0 + t) * 3 + 0]];
            uint32_t p1 = pk.vt_point[me->vert0 + pk.tris[(me->tri0 + t) * 3 + 1]];
            uint32_t p2 = pk.vt_point[me->vert0 + pk.tris[(me->tri0 + t) * 3 + 2]];
            if (p0 >= np || p1 >= np || p2 >= np) continue;
            uint32_t r0 = uf_find(par, p0), r1 = uf_find(par, p1), r2 = uf_find(par, p2);
            if (r0 != r1) par[r1] = r0;
            r0 = uf_find(par, p0); r2 = uf_find(par, p2);
            if (r0 != r2) par[r2] = r0;
        }
        const float *uv0 = (const float *)attr_data(&pk, (int)m, "UV0", BODY_DOMAIN_VERTEX, BODY_TYPE_F32, 2);
        printf("    {\"name\":\"%s\",\"components\":[\n", body_str(&pk, me->name));
        int first = 1;
        uint32_t maxinf = pk.max_infl ? pk.max_infl : 4;
        if (maxinf > 8) maxinf = 8;
        for (uint32_t r = 0; r < np; r++) {
            if (uf_find(par, r) != r) continue;
            uint32_t n = 0, nt = 0, boundary = 0;
            float minx=1e9f,miny=1e9f,minz=1e9f,maxx=-1e9f,maxy=-1e9f,maxz=-1e9f;
            float umin=1e9f,vmin=1e9f,umax=-1e9f,vmax=-1e9f;
            uint32_t hist[512] = {0};
            for (uint32_t p = 0; p < np; p++) {
                if (uf_find(par, p) != r) continue;
                n++;
                float x = pk.pt_pos[(me->point0+p)*3+0];
                float y = pk.pt_pos[(me->point0+p)*3+1];
                float z = pk.pt_pos[(me->point0+p)*3+2];
                if (x<minx) minx=x; if (x>maxx) maxx=x;
                if (y<miny) miny=y; if (y>maxy) maxy=y;
                if (z<minz) minz=z; if (z>maxz) maxz=z;
                float best=-1; uint32_t bb=0;
                for (uint32_t inf=0; inf<maxinf; inf++) {
                    float w = pk.pt_wgt[(me->point0+p)*maxinf+inf];
                    uint16_t b = pk.pt_bone[(me->point0+p)*maxinf+inf];
                    if (w>best) { best=w; bb=b; }
                }
                if (bb<512) hist[bb]++;
            }
            if (!n) continue;
            for (uint32_t t = 0; t < me->n_tris; t++) {
                uint32_t i0 = pk.tris[(me->tri0+t)*3+0];
                uint32_t p0 = pk.vt_point[me->vert0+i0];
                if (p0 < np && uf_find(par, p0)==r) {
                    nt++;
                    if (uv0) {
                        for (int k=0;k<3;k++) {
                            uint32_t vi = pk.tris[(me->tri0+t)*3+(uint32_t)k];
                            float u = uv0[2*vi], v = uv0[2*vi+1];
                            if (u<umin) umin=u; if (u>umax) umax=u;
                            if (v<vmin) vmin=v; if (v>vmax) vmax=v;
                        }
                    }
                }
            }
            /* Count boundary edges: edges used once. */
            {
                uint32_t ecount = nt * 3;
                uint32_t *ea = (uint32_t *)malloc(ecount * sizeof(uint32_t));
                uint32_t *eb = (uint32_t *)malloc(ecount * sizeof(uint32_t));
                uint32_t ne = 0;
                if (ea && eb) {
                    for (uint32_t t = 0; t < me->n_tris; t++) {
                        uint32_t i0 = pk.tris[(me->tri0+t)*3+0];
                        uint32_t p0 = pk.vt_point[me->vert0+i0];
                        if (p0 >= np || uf_find(par, p0) != r) continue;
                        for (int k=0;k<3;k++) {
                            uint32_t a = pk.vt_point[me->vert0 + pk.tris[(me->tri0+t)*3+(uint32_t)k]];
                            uint32_t b = pk.vt_point[me->vert0 + pk.tris[(me->tri0+t)*3+(uint32_t)((k+1)%3)]];
                            if (a>b) { uint32_t tmp=a; a=b; b=tmp; }
                            ea[ne]=a; eb[ne]=b; ne++;
                        }
                    }
                    for (uint32_t i=0;i<ne;i++) {
                        int uses=0;
                        for (uint32_t j=0;j<ne;j++) if (ea[j]==ea[i] && eb[j]==eb[i]) uses++;
                        if (uses==1) boundary++;
                    }
                }
                free(ea); free(eb);
            }
            uint32_t db=0, dc=0;
            for (uint32_t b=0;b<512 && b<pk.n_bones;b++) if (hist[b]>dc) { dc=hist[b]; db=b; }
            if (!first) printf(",\n");
            first = 0;
            printf("      {\"id\":%u,\"points\":%u,\"tris\":%u,\"boundary_edges\":%u,"
                   "\"bbox\":{\"min\":[%.5f,%.5f,%.5f],\"max\":[%.5f,%.5f,%.5f]},"
                   "\"uv\":[%.4f,%.4f,%.4f,%.4f],\"bone\":\"%s\"}",
                   r, n, nt, boundary, minx,miny,minz, maxx,maxy,maxz,
                   umin>1e8f?0:umin, vmin>1e8f?0:vmin, umax<-1e8f?0:umax, vmax<-1e8f?0:vmax,
                   db<pk.n_bones ? body_str(&pk, pk.bones[db].name) : "");
        }
        printf("\n    ]}%s\n", m+1<pk.n_meshes ? "," : "");
        free(par);
    }
    printf("  ]\n}\n");
    body_free(&pk);
    return 0;
}
