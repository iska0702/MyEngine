cbuffer SkyboxConstantBuffer : register(b0)
{
    row_major float4x4 InvViewProj;
    float4 LightColor;
    float4 LightDir;
    float4 SkyColor;
    float4 Celestial;
};

#include "celestial_common.hlsl"

struct VSInput
{
    uint VertexID : SV_VertexID;
};

struct PSInput
{
    float4 position : SV_POSITION;
    float3 viewDir : TEXCOORD0;
};

PSInput VSMain(VSInput input)
{
    PSInput result;
    float2 texcoord = float2((input.VertexID << 1) & 2, input.VertexID & 2);
    result.position = float4(texcoord * float2(2.0f, -2.0f) + float2(-1.0f, 1.0f), 1.0f, 1.0f);
    result.position.z = 1.0f;
    float4 unprojected = mul(result.position, InvViewProj);
    result.viewDir = unprojected.xyz / unprojected.w;
    return result;
}

struct PSOutput
{
    float4 color : SV_TARGET0;
    float4 velocity : SV_TARGET1;
};

PSOutput PSMain(PSInput input)
{
    float3 dir = normalize(input.viewDir);
    float t = saturate(dir.y);
    float tPow = pow(t, 0.6f);

    float sunElev = -LightDir.y;
    float intensity = dot(LightColor.rgb, float3(0.333f, 0.333f, 0.333f));
    float cloudDensity = LightColor.w;
    float overcast = saturate((cloudDensity - 0.85f) / 1.60f);
    float nightWeight = NightMoonVisibility(LightDir.xyz);
    float nonNightWeight = (1.0f - nightWeight) * saturate(sunElev * 5.0f + 0.1f);
    // Базовый цвет неба (управляется через SkyColor, LightColor и Overcast)
    float3 nightHorizon = float3(0.012f, 0.024f, 0.055f) * min(intensity * 3.0f, 1.0f);
    float3 nightZenith = float3(0.004f, 0.008f, 0.020f) * min(intensity * 3.0f, 1.0f);
    
    float3 skyBase = lerp(SkyColor.rgb, nightHorizon, nightWeight);
    float3 horizonColor = lerp(skyBase * 0.7f, nightHorizon, nightWeight);
    float3 zenithColor = lerp(skyBase * 1.3f, nightZenith, nightWeight);

    // Rainy Overcast Sky Palette (Atmospheric Slate Gray & Wet Mist Absorption)
    float3 stormHorizon = float3(0.24f, 0.28f, 0.38f) * min(intensity * 2.0f, 1.0f);
    float3 stormZenith = float3(0.12f, 0.15f, 0.22f) * min(intensity * 2.0f, 1.0f);
    horizonColor = lerp(horizonColor, stormHorizon, overcast * 0.85f);
    zenithColor = lerp(zenithColor, stormZenith, overcast * 0.85f);

    float3 skyGradient = lerp(horizonColor, zenithColor, tPow);

    // Источник света (Солнце днём / Луна ночью)
    float3 lightDir = normalize(-LightDir.xyz);
    // Twilight is directional: warm solar horizon, cool opposite hemisphere.
    float dusk=smoothstep(-.18f,.01f,sunElev)*(1-smoothstep(.12f,.40f,sunElev));
    float2 sunHorizontal=lightDir.xz/max(length(lightDir.xz),.001f);
    float2 viewHorizontal=dir.xz/max(length(dir.xz),.001f);
    float towardSun=dot(viewHorizontal,sunHorizontal);
    float warmLobe=pow(saturate((towardSun+.15f)/1.15f),2.5f);
    float horizonGlow=exp(-max(dir.y,0)*4.0f);
    float3 coolTwilight=lerp(float3(.075f,.095f,.18f),float3(.035f,.065f,.15f),tPow);
    float3 duskSky=coolTwilight*lerp(.55f,1.0f,saturate(towardSun*.5f+.5f));
    duskSky+=float3(.65f,.22f,.065f)*warmLobe*horizonGlow*(1-overcast*.65f) * Celestial.x;
    skyGradient=lerp(skyGradient,duskSky,dusk);

    float bodyDot = dot(dir, lightDir);
    float bodyDist = acos(clamp(bodyDot, -1.0f, 1.0f));

    float3 celestialGlow = float3(0.0f, 0.0f, 0.0f);
    if (nonNightWeight > 0.05f)
    {
        // Дневное солнце (рассеивается и смягчается под дождевыми облаками)
        float scatterExponent = lerp(3.5f, 1.6f, overcast);
        float scatter = exp(-bodyDist * scatterExponent);
        celestialGlow += LightColor.rgb * scatter * lerp(1.0f, 0.35f, overcast) * nonNightWeight;
        
        float diskThreshold = lerp(0.9985f, 0.9930f, overcast);
        float disk = smoothstep(diskThreshold, 0.9996f, bodyDot);
        celestialGlow += LightColor.rgb * lerp(15.0f, 1.8f, overcast) * disk * nonNightWeight;
    }
    
    float3 finalSky = skyGradient + celestialGlow + MoonRadiance(dir, LightDir.xyz, Celestial.y);
    // Защита от NaN
    if (!any(isfinite(finalSky))) finalSky = float3(0.05f, 0.1f, 0.2f);
    finalSky = max(0.0f, finalSky);

    // Лёгкая экспозиция
    float3 hdrColor = finalSky * 1.5f;

    PSOutput output;
    output.color = float4(hdrColor, 1.0f);
    output.velocity = float4(0.0f, 0.0f, 0.0f, 0.0f);
    return output;
}