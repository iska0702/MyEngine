#ifndef ENGINE_CELESTIAL_COMMON
#define ENGINE_CELESTIAL_COMMON

float NightMoonVisibility(float3 incomingSun) {
    return smoothstep(.015f, .17f, incomingSun.y);
}

float3 MoonDirection(float3 incomingSun) {
    return normalize(float3(incomingSun.x, max(.18f, incomingSun.y), incomingSun.z));
}

float3 MoonRadiance(float3 direction, float3 incomingSun, float intensity) {
    float visibility = NightMoonVisibility(incomingSun) * intensity;
    if (visibility <= 0 || direction.y <= 0) return 0;
    float3 moon = MoonDirection(incomingSun);
    float facing = dot(direction, moon);
    float halo = pow(saturate(facing), 160.f) * .025f;
    float disk = smoothstep(.999942f, .999958f, facing);
    float surface = 1.f;
    if (disk > 0) {
        float3 axis = abs(moon.y) > .98f ? float3(1,0,0) : float3(0,1,0);
        float3 right = normalize(cross(axis, moon));
        float2 uv = float2(dot(direction, right), dot(direction, cross(moon, right))) / .0105f;
        float maria = sin(uv.x * 9.f + sin(uv.y * 14.f)) * cos(uv.y * 12.f + uv.x * 4.f);
        surface = (.86f + .14f * maria) * lerp(.68f, 1.f, sqrt(saturate(1.f - dot(uv,uv))));
    }
    return float3(.74f,.83f,1.f) * (disk * surface * 3.3f + halo) * visibility;
}
#endif
