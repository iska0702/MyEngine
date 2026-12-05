#ifndef IDK_WATER_COMMON
#define IDK_WATER_COMMON

float3 WaterRippleNormal(float3 normal, float2 world, float time, float rain, float footprint)
{
    float2 a = float2(.88, .47), b = float2(-.32, .95), c = float2(.73, -.68);
    float2 slope = a * (.12 * cos(dot(world, a) * 9.1 - time * 2.7))
                 + b * (.085 * cos(dot(world, b) * 16.3 - time * 3.6))
                 + c * (.04 * cos(dot(world, c) * 32.7 - time * 5.2));
    float2 tile = floor(world * 2.8);
    float2 seed = frac(sin(float2(dot(tile, float2(127.1,311.7)),
                                 dot(tile, float2(269.5,183.3)))) * 43758.5453);
    float2 fromDrop = frac(world * 2.8) - (.32 + .36 * seed);
    float distanceFromDrop = length(fromDrop);
    float age = frac(time * 1.45 + seed.x + seed.y);
    float ring = distanceFromDrop - age * .32;
    float pulse = sin(ring * 115.0) * (1.0 - smoothstep(.005, .045, abs(ring))) *
        (1.0 - age) * (1.0 - smoothstep(.20, .31, distanceFromDrop));
    slope += fromDrop / max(distanceFromDrop, .015) * pulse * saturate(rain) * .25;
    slope *= 1.0 - smoothstep(.025, .16, footprint);
    return normalize(normal - float3(slope.x, 0, slope.y) * abs(normal.y));
}

#endif
