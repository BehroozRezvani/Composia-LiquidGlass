// One oversized triangle covers the destination tile.
float4 vertex(uint index : SV_VertexID) : SV_Position {
    return float4(index == 1 ? 3 : -1, index == 2 ? -3 : 1, 0, 1);
}

cbuffer Glass : register(b0) {
    float2 origin, extent;
    float radius, inset, depth, blur;
    float2 light;
    float pressure, tint;
    float widening;
    float2 texel;
    float scale;
};

Texture2D backdrop : register(t0);
SamplerState linearClamp : register(s0);

float3 sampleScene(float2 p) {
    return backdrop.SampleLevel(linearClamp, p * texel, 0).rgb;
}

// Eight surrounding samples keep the center legible while diffusing high frequencies.
float3 diffuse(float2 p, float spread) {
    float2 a = float2(spread, 0);
    float2 b = float2(.707, .707) * spread;
    return (sampleScene(p) * 4 + sampleScene(p+a) + sampleScene(p-a) +
        sampleScene(p+a.yx) + sampleScene(p-a.yx) +
        sampleScene(p+b) + sampleScene(p-b) +
        sampleScene(p+float2(b.x,-b.y)) + sampleScene(p+float2(-b.x,b.y))) / 12;
}

float4 lens(float4 position : SV_Position) : SV_Target {
    float2 p = position.xy / scale;
    float2 local = p - extent * .5;
    float2 halfSize = extent * .5 - inset;
    halfSize.x += widening;
    float r = min(radius, min(halfSize.x, halfSize.y));
    float2 q = abs(local) - halfSize + r;
    float2 corner = max(q, 0);
    float d = length(corner) + min(max(q.x,q.y), 0) - r;
    float2 normal = sign(local) * (max(q.x, q.y) > 0 ?
        corner / max(length(corner), .0001) : (q.x > q.y ? float2(1,0) : float2(0,1)));
    float mask = saturate(.5 - d * scale);
    float shadow = .27 * exp(-max(0, d - normal.y * 2) * .53) *
        saturate((inset - d) * .6);
    // A thin caustic borrows the colour of the surface opposite this edge.
    float3 spill = sampleScene(origin + p - normal * min(r, 14.0)) *
        (.28 * saturate(normal.y) * exp(-abs(d - 2.0)) * shadow);
    if (mask == 0) return float4(spill, shadow);

    // Rounded bevel, with an almost flat center. Refract a view ray from
    // air into glass (n = 1.48) and intersect the plane behind the lens.
    float bevel = min(20, r * .86);
    float slope = saturate(1 + d / max(bevel, .1));
    float3 n = float3(normal * slope, sqrt(saturate(1 - slope*slope)));
    float3 ray = refract(float3(0,0,-1), n, 1 / 1.48);
    float2 bend = ray.xy / max(.1, -ray.z) * bevel * (1.53 + .5 * pressure) * depth;
    float2 at = origin + p + bend;
    float3 color = diffuse(at, blur * (2.6 - slope * 1.4));
    float2 fringe = bend * .045;
    color.r = lerp(color.r, sampleScene(at + fringe).r, .48);
    color.b = lerp(color.b, sampleScene(at - fringe).b, .48);

    // Tinted transmission, a reflected strip of neighbouring scenery and
    // grazing highlights. Keep the shadow outside the premultiplied edge.
    float3 reflected = sampleScene(origin + p + normal * (5 + 18 * slope));
    float fresnel = .04 + .96 * pow(1 - n.z, 3);
    float facing = dot(normal, light / max(.001, length(light)));
    float rim = exp(-abs(d + .65) * 1.45);
    float glint = pow(abs(facing), 5);
    // Darken bright content behind white symbols. Light lenses do the reverse
    // for dark text without losing the colour of the illustration.
    float luminance = dot(color,float3(.213,.715,.072));
    float veil = .16 + pressure * .12 + max(0,tint) * (1 - .45 * luminance);
    color = lerp(color, float3(.88,.93,1), saturate(veil));
    color /= 1 + saturate(-tint) * 2.3 * luminance;
    color = lerp(color, reflected, .42 * fresnel);
    color += (.04 + .34 * glint) * pow(slope, 3);
    color += rim * (.32 + .54 * glint) + .13 * exp(-abs(d + 3.3) * .76) * saturate(-facing);
    color += .045 * saturate(.5 - local.y / extent.y);
    float alpha = mask + (1 - mask) * shadow;
    return float4(saturate(color) * mask + (1 - mask) * spill, alpha);
}
