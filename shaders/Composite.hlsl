Texture2D sourceTexture : register(t0);
Texture3D lutTexture : register(t1);
SamplerState linearSampler : register(s0);

cbuffer Params : register(b0) {
    float opacity;
    float wipe;
    float useLut;
    float pad;
};

struct VSOut {
    float4 pos : SV_Position;
    float2 uv : TEXCOORD0;
};

VSOut vsMain(uint id : SV_VertexID) {
    float2 corners[3] = { float2(-1, -1), float2(-1, 3), float2(3, -1) };
    VSOut o;
    o.pos = float4(corners[id], 0, 1);
    o.uv = float2((corners[id].x + 1) * 0.5, 1 - (corners[id].y + 1) * 0.5);
    return o;
}

float4 psMain(VSOut i) : SV_Target {
    if (i.uv.x > wipe) discard;
    float4 c = sourceTexture.Sample(linearSampler, i.uv);
    if (useLut > 0.5) {
        float3 graded = lutTexture.Sample(linearSampler, saturate(c.rgb));
        c.rgb = graded;
    }
    c.a *= opacity;
    c.rgb *= c.a;
    return c;
}
