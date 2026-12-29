// SF3-PC-Origin - the setting 貼圖: a texture between its dots, for VDP1's models (vdp1.hlsl) and VDP2's ground (vdp2.hlsl).
// Colours here are 0-31 a channel, with parts; the filters see them as brightness and two differences, which count less
// as they do for the eye.
float3 to_eye(float3 c) { float y = dot(c, float3(0.30, 0.59, 0.11)); return float3(y, (c.r - y) * 0.6, (c.b - y) * 0.5); }
float3 from_eye(float3 e) { float r = e.x + e.y / 0.6, b = e.x + e.z / 0.5; return float3(r, (e.x - 0.30 * r - 0.11 * b) / 0.59, b); }

// The colour at f (0-1 across and down) between the middle four of 4 x 4 dots, px as the eye sees them (0 where `on` is 0),
// blended or, with `redraw`, along the edges; foot: dots to a pixel of the output. False: nothing is drawn there. A
// transparent dot has no colour but takes its part of the place: the edge is where half of what is around is transparent.
// With SHARES how much each dot counted is left in shares (only there: the compiler rounds VDP1's differently with it).
#ifdef SHARES
static float shares[16];
#endif
bool between(float3 px[16], float on[16], float2 f, bool redraw, float foot, out float3 col) {
    float3 sum = 0;
    float much = 0;
    int i;
#ifdef SHARES
    [unroll] for (i = 0; i < 16; ++i) shares[i] = 0;
#endif
    if (!redraw) {
        [unroll] for (i = 0; i < 4; ++i) {
            int k = 5 + (i & 1) + (i >> 1) * 4;
            float w = ((i & 1) ? f.x : 1 - f.x) * ((i >> 1) ? f.y : 1 - f.y) * on[k];
            sum += px[k] * w; much += w;
#ifdef SHARES
            shares[k] = w;
#endif
        }
        col = from_eye(sum / max(much, 1e-4));
        return much >= 0.5 - 1.0 / 256;
    }
    // Which way the picture runs here: the slopes at the four dots around, squared so that both sides of a thin line agree.
    float3 g = 0;
    [unroll] for (i = 0; i < 4; ++i) {
        int k = 5 + (i & 1) + (i >> 1) * 4;
        #define P(n) float4(px[n], on[n] * 12)
        float4 gx = P(k - 3) - P(k - 5) + 2 * (P(k + 1) - P(k - 1)) + P(k + 5) - P(k + 3);
        float4 gy = P(k + 3) - P(k - 5) + 2 * (P(k + 4) - P(k - 4)) + P(k + 5) - P(k - 3);
        g += float3(dot(gx, gx), dot(gx, gy), dot(gy, gy)) * ((i & 1) ? f.x : 1 - f.x) * ((i >> 1) ? f.y : 1 - f.y);
    }
    float2 turn = float2(g.x - g.z, 2 * g.y);                               // twice the angle of the steepest way
    float len = length(turn), sure = len / (g.x + g.z + 20);
    turn = len > 1e-4 ? turn / len : float2(1, 0);
    // Each dot's share: a narrow bell across the edge, a long one along it. It ends before the 16 dots do.
    float narrow = lerp(1.5, 2.2, sure), wide = lerp(1.5, 0.35, sure);
    float share[16];
    float all = 0;
    [unroll] for (i = 0; i < 16; ++i) {
        float2 d = float2((i & 3) - 1, (i >> 2) - 1) - f, e = saturate(1 - d * d / 4);
        float across = 0.5 * (dot(d, d) + (d.x * d.x - d.y * d.y) * turn.x + 2 * d.x * d.y * turn.y);
        float w = exp(-across * narrow - (dot(d, d) - across) * wide) * e.x * e.x * e.y * e.y;
        all += w;
        share[i] = w * on[i];
        much += share[i]; sum += px[i] * share[i];
    }
#ifdef SHARES
    shares = share;
#endif
    col = 0;
    if (much < (0.5 - 1.0 / 256) * all) return false;
    float3 mean = sum / much;
    // An edge comes out of this as a ramp. It is made steep by asking again only those dots that look like the answer;
    // where all look much the same nothing changes.
    float spread = 0;
    [unroll] for (i = 0; i < 16; ++i) { float3 d = px[i] - mean; spread += dot(d, d) * share[i]; }
    float same = 1 / (1 + spread / much * (0.18 + 2 * saturate(foot)));
    [unroll] for (int n = 0; n < 2; ++n) {
        float3 s2 = 0;
        float m2 = 0;
        [unroll] for (i = 0; i < 16; ++i) { float3 d = px[i] - mean; float w = share[i] * exp(-0.5 * dot(d, d) * same); s2 += px[i] * w; m2 += w; }
        mean = s2 / max(m2, 1e-6);
    }
    col = from_eye(mean);
    return true;
}
