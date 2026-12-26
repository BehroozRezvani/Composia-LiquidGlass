// Material and lighting adapted from liquid-glass. See THIRD_PARTY_NOTICES.md.
float4 vertex(uint index : SV_VertexID) : SV_Position {
    return float4(index == 1 ? 3 : -1, index == 2 ? -3 : 1, 0, 1);
}

cbuffer Glass : register(b0) {
    float2 origin, extent;
    float radius, inset, depth, blur;
    float2 light;
    float pressure, tint;
    float widening;
    uint material;
    float frost, lightMix;
    float4 anchor, panel;
    float panelRadius, softness, neck, panelTint;
    float2 panelLight, contact;
    float reflection, scale;
    float2 texel;
};

static const uint Liquid = 0, Hybrid = 1, Frosted = 2, Clear = 3, Thumb = 4;
Texture2D backdrop : register(t0);
SamplerState linearClamp : register(s0);

float3 scene(float2 p, float lod = 0) {
    return backdrop.SampleLevel(linearClamp, p * texel, lod).rgb;
}

float luma(float3 c) { return dot(c, float3(.2126, .7152, .0722)); }
float peak(float3 c) { return max(max(c.r, c.g), c.b); }
float chroma(float3 c) { return peak(c) + peak(-c); }
float square(float x) { return x * x; }

float cover(float d) { return 1 - smoothstep(-.8, .8, d * scale); }

float hairline(float d, float width) {
    float edge = 7 * (cover(d - width * .173) + cover(d - width * .827)) + 16 * cover(d - width * .5);
    return max(edge / 30 - cover(d), 0);
}

// Gather the blurred scene before tone mapping. Mip filtering covers the space
// between the spiral samples even when a DIP spans several device pixels.
float3 diffuse(float2 p, float sigma, bool dark) {
    sigma = max(.001, sigma);
    float lod = max(log2(sigma * scale * .8) - .5, 0);
    float gamma = dark ? .8 : 1.4;
    float3 sum = 0;
    float total = 0;
    [unroll] for (int i = 0; i < 32; ++i) {
        float f = i + .5;
        float r = sqrt(f / 32) * 2.5;
        float a = f * 2.39996323;
        float w = exp(-.5 * r * r);
        float2 offset = r * float2(cos(a), sin(a));
        sum += pow(max(scene(p + sigma * offset, lod), 0), gamma) * w;
        total += w;
    }
    return pow(max(sum / total, 0), 1 / gamma);
}

float profile(float within, float band) {
    float t = saturate(within / max(.001, band));
    return 1 - sqrt(t * (2 - t));
}

float3 face(float2 p, float2 n, float d, float halfMin, float dye) {
    bool dark = tint < 0;
    bool bare = material == Clear;
    float band = min(20, halfMin * (bare ? .72 : .5));
    float bend = profile(max(0, -d), band);
    float2 pull = n * min(bare ? 1.3 * halfMin : halfMin, 60) * depth * bend;
    float2 at = p - pull;
    float3 result;
    if (bare) {
        float2 split = .22 * bend * pull;
        result = float3(scene(at + split).r, scene(at).g, scene(at - split).b);
        // Keep untinted glass clear. Control ink needs a light or dark backing.
        float y = luma(result);
        result = lerp(result, 1, saturate(1.7 * dye) * (1 - .5 * y));
        result /= 1 + saturate(-dye) * 2.3 * y;
    } else {
        float3 c = diffuse(at, frost, dark);
        float y = luma(c);
        float lift = dark ? 30.0 / 255 : 128.0 / 255;
        float gain = dark ? (material == Hybrid ? .62 : .83) : .55;
        float curve = dark ? (material == Hybrid ? .34 : .405) : .06;
        float saturation = (dark ? 1.3 : 1.2) * (1 - .38 * smoothstep(.12, .72, chroma(c)));
        c = saturate(lift + y * (gain - curve * y) + (c - y) * saturation);
        if (d > -1) {
            float outer = max(16, halfMin * .5) * profile(-d, max(16, halfMin * .4));
            c = lerp(c, diffuse(p + n * outer, frost, dark), .6 * saturate(1 + d));
        }
        result = c;
    }
    return result;
}

float3 finishFace(float3 c, float2 p, float2 n, float d, float halfMin, float3 source) {
    bool dark = tint < 0;
    bool bare = material == Clear;
    float within = max(0, -d);
    float follow = material == Hybrid ? source.z : 0;
    float2 aim = lerp(float2(0, -1), source.xy, follow);
    float facing = dot(n, aim / max(.001, length(aim)));
    float bump = smoothstep(0, 7, within) * (1 - smoothstep(7, 18, within));
    c *= 1 - .019 * (max(0, facing) * bump + (1 - abs(facing)) * (1 - smoothstep(5, 17, within)));
    float shine = bare ? (dark ? .22 : .165) : (dark ? .275 : .198);
    if (material == Hybrid) shine *= 1.5;
    float highlight = pow(abs(facing), 3) * lerp(1, facing > 0 ? 2.8 : .6, follow);
    float mask = max(cover(d), .0001);
    c += (1 - c) * (dark ? .0825 : .099) * highlight * saturate(1 - within / 6);
    c = saturate(c + shine * highlight * hairline(-d, 1.02) / mask);

    // A bright neighbour can cast its colour into the inside of the rim.
    float reach = min(bare ? 5 : 12, .6 * halfMin);
    if (within < reach) {
        float2 edge = p - n * d;
        float2 ray = n * 60;
        float lod = bare ? 0 : log2(max(1, frost * 1.6 * scale));
        float3 farColor = scene(edge + ray, lod);
        float3 nearby = max(.42 * scene(edge + .33 * ray, lod) + .34 * scene(edge + .66 * ray, lod)
                            + .24 * farColor, .62 * farColor);
        float3 delta = max(nearby - scene(edge, lod), 0);
        float amount = bare ? .55 : rsqrt(.05 + peak(delta));
        float wash = .3 * square(1 - within / reach) + .76 * hairline(-d, 1.2) / mask;
        c += (1 - c) * delta * amount * smoothstep(.008, .075, chroma(nearby)) * wash * reflection;
    }
    return c;
}

float3 patch(float2 p, float2 across, float lod) {
    return .4 * scene(p, lod) + .3 * (scene(p + across, lod) + scene(p - across, lod));
}

// The mirror looks farther away towards the edge. Compare both sides so
// uniform scenery keeps its tint, even under a bright sky.
float3 mirror(float3 c, float2 p, float2 n, float d, float halfMin, float rim, float strength,
              float shine, float back) {
    float reach = clamp(halfMin * 1.1, 24, 96);
    float into = saturate(-d / (.58 * halfMin));
    if (into >= 1 || reflection <= 0) return c + shine;
    float2 edge = p - n * d;
    float2 across = float2(-n.y, n.x) * reach * .7;
    float lod = log2(max(1, reach * scale));
    float3 seen = 0, under = 0;
    [unroll] for (int i = 0; i < 3; ++i) {
        float ahead = reach * (1 - into) * (.4 + .3 * i);
        float weight = i == 0 ? .25 : i == 1 ? .35 : .4;
        seen += patch(edge + n * ahead, across, lod) * weight;
        under += patch(edge - n * min(ahead, halfMin), across, lod) * weight;
    }
    // The far edge picks up the colour of the surroundings. Leave
    // neutral and very dark reflections white.
    float high = peak(seen);
    float3 bounce = lerp(1, seen / max(.001, high), smoothstep(.08, .5, high));
    float3 rimColor = lerp(1, bounce, saturate(n.y) * .6);
    c += lerp(rimColor, bounce * .6, back * .85) * shine;
    float3 delta = (seen - under) * 1.8;
    float3 hue = delta / max(.0001, peak(abs(delta)));
    float band = .7 * (1 - into) * smoothstep(0, 1.8, -d);
    float amount = saturate(max(rim, band) * strength * reflection) * saturate(peak(abs(delta)));
    c *= 1 - max(-hue, 0) * amount * .65;
    return c + max(saturate(under + hue) - c, 0) * amount;
}

// The overhead reflection dims linear light across the face. Apply it
// in the local coordinates of each lens, including a separating menu.
float3 overhead(float2 uv, float strength) {
    float top = (1 - smoothstep(-.05, .75, uv.y)) * (1 - uv.x * .12) * .18 + .02;
    return pow(saturate(1 - float3(1, 1, .72) * top * strength), 1 / 2.2);
}

float3 liquidLight(float3 c, float2 p, float2 n, float d, float halfMin, float bevel, float strength,
                   float3 source, float y, float unit) {
    float up = saturate(-n.y), down = saturate(n.y);
    float left = saturate(-n.x), right = saturate(n.x);
    float facing = dot(n, source.xy / max(.001, length(source.xy)));
    float aim = .9 * square(saturate(facing)) + .55 * square(saturate(-facing));
    float studio = .9 * right * right * exp(-square(y * 2)) + .2 * down * down + .55 * left * left;
    float width = max(1.1 / scale, unit);
    float rim = 1 - smoothstep(0, 1.6 * width, abs(d + 1.8 * width));
    float t = saturate(-d / bevel);
    float slope = 1 - pow(t, 1 / 1.4);
    float height = sqrt(saturate(1 - slope * slope));
    float fresnel = pow(saturate(1 - height), 6);
    float ring = exp(-square((d / bevel + .45) / .26));
    float shade = 1 - .15 * strength * ring * (.9 * right + .5 * up + .4 * left + .3 * down);
    shade *= 1 - .2 * strength * left * smoothstep(-.73, -.13, d / bevel);
    float inner = smoothstep(-.19, -.024, d / bevel);
    shade *= 1 - .22 * strength * inner * (up + left * .6 + right * .3 + down * .15);
    c *= pow(saturate(shade), 1 / 2.2);
    float lean = source.z * .4;
    float shine = strength * (.55 * rim * lerp(studio, aim, lean) +
                              .02 * fresnel * lerp(right, saturate(facing), lean));
    c = mirror(c, p, n, d, halfMin, rim, strength, shine, lerp(left, saturate(-facing), lean));
    c += strength * .08 * float3(1, .92, .86) * down * smoothstep(.72, .98, 1 - height);
    return c;
}

// OneMoreThink defines the bevel, displacement and blur in a 120-unit
// design space. Convert distances to DIPs before sampling the scene.
float3 liquid(float2 p, float2 n, float d, float bevel, float unit, float force) {
    bool thumb = material == Thumb;
    float edge = saturate(1 - smoothstep(0, .35 * bevel, -d));
    float pull = thumb ? depth : depth * unit * lerp(44, 37, force);
    float2 bend = -n * pull * pow(edge, 1.6);
    float lod = blur * lerp(.35, 2.2, pow(edge, 1.3));
    if (thumb) lod = lerp(4, lod, pressure);
    lod = max(0, lod + log2(scale * (thumb ? 1 : unit / 2.27)));
    float2 at = p + bend;
    float2 split = bend * .042 * (thumb ? pressure : 1);
    return float3(scene(at + split, lod).r, scene(at, lod).g, scene(at - split, lod).b);
}

// Rounded box distance and outward normal in DIPs.
float3 field(float2 local, float2 halfSize, float r) {
    float2 q = abs(local) - halfSize + r;
    float2 corner = max(q, 0);
    float len = length(corner);
    float2 outward = len > 0 ? corner / max(len, .0001) : (q.x > q.y ? float2(1,0) : float2(0,1));
    return float3(sign(local) * outward, len + min(max(q.x, q.y), 0) - r);
}

// Smooth union with the reference popup's peaked falloff. Differentiate
// the varying softness too, so the reflection bends around the neck.
float3 joined(float2 p, out float share) {
    float2 local = p - anchor.xy - anchor.zw * .5;
    float3 a = field(local, anchor.zw * .5, radius);
    float3 b = field(p - panel.xy - panel.zw * .5, panel.zw * .5, panelRadius);
    float width = max(neck, .001);
    float x = local.x / width;
    float falloff = sqrt(x * x + .04);
    float k = max(.001, softness * exp(.2 - falloff));
    share = saturate(.5 + .5 * (a.z - b.z) / k);
    float3 shape = lerp(a, b, share);
    float smoothness = k * share * (1 - share);
    shape.z -= smoothness;
    shape.x += smoothness * x / (width * falloff);
    // Opposing normals cancel inside the bridge. Retain that falloff so
    // the bend eases through zero instead of flipping at the midpoint.
    shape.xy /= max(length(shape.xy), 1);
    return shape;
}

float4 lens(float4 position : SV_Position) : SV_Target {
    float2 local = position.xy / scale - extent * .5;
    float2 halfSize = extent * .5 - inset + float2(widening, 0);
    float halfMin = max(.01, min(halfSize.x, halfSize.y));
    float r = min(radius, halfMin);
    float3 shape = field(local, halfSize, r);
    float share = 0;
    float2 lightExtent = halfSize * 2;
    float2 uv = local / max(halfSize, .001);
    if (anchor.z > 0) {
        shape = joined(position.xy / scale, share);
        float2 size = lerp(anchor.zw, panel.zw, share);
        halfMin = min(size.x, size.y) * .5;
        r = lerp(radius, panelRadius, share);
        local = position.xy / scale - anchor.xy - anchor.zw * .5;
        lightExtent = anchor.zw;
        float2 panelLocal = position.xy / scale - panel.xy - panel.zw * .5;
        uv = lerp(local / anchor.zw, panelLocal / panel.zw, share) * 2;
    }
    float2 n = shape.xy;
    float d = shape.z;
    float2 p = origin + position.xy / scale;
    float aa = max(fwidth(d), .0001);
    float mask = material == Liquid ? 1 - smoothstep(-aa, aa, d) : cover(d);
    bool liquidRim = material == Liquid || material == Thumb || (material == Hybrid && tint < 0);
    float force = saturate(pressure) * (1 - share);
    // On tall, tight-cornered panels the bevel is limited by the radius.
    // Scale the pull, filtering and rim with that same bevel.
    float designBevel = lerp(50.4, 62, force);
    float unit = min(halfMin / 60, max(.1, r * 1.2) / designBevel);
    float shadow = 0;
    if (mask < 1) {
        // Fade at the tile boundary, independently of the moving edge.
        // The available room differs on each side of a stretched button.
        float2 room = min(position.xy, extent * scale - position.xy);
        float fade = smoothstep(.5, .5 + 2 * scale, min(room.x, room.y));
        if (material == Thumb) {
            shadow = .22 * exp(-max(0, d - n.y * 2) * .53) * saturate((inset - d) * .6) * pressure *
                     saturate((extent.x * .5 - abs(local.x)) / 2.5);
        } else if (material == Liquid) {
            float offset = lerp(11, 22, force) * n.y;
            float soft = lerp(20.4, 34, force);
            float nearShade = 1 - smoothstep(-6, soft, d / unit - offset);
            float farShade = 1 - smoothstep(-10, soft * 1.5, d / unit - offset * 1.6);
            float cast = (nearShade + farShade) * lerp(.066, .12, force) * smoothstep(-4, 14, d / unit);
            shadow = (1 - pow(saturate(1 - cast), 1 / 2.2)) * fade * lerp(.08, 1, smoothstep(-.1, .9, uv.y));
        } else {
            float size = saturate((2 * halfMin - 64) / 96);
            float offset = lerp(7, 8, size) * n.y;
            float width = lerp(2.2, 12, size);
            shadow = lerp(.012, .06, size) * fade * (1 - smoothstep(-2 * width, 2 * width, d - offset));
        }
    }
    if (!liquidRim && abs(d) < 2) {
        float weight = material == Clear ? .34 : tint < 0 ? .46 : .38;
        float side = lerp(1, tint < 0 ? 0 : .3, abs(n.y));
        shadow += (1 - shadow) * hairline(d, .85) * min(.9, weight * side / max(.35, luma(scene(p))));
    }
    if (mask == 0) return float4(0, 0, 0, shadow);
    float bevel = max(.1, unit * designBevel);
    float3 c;
    float3 source = lerp(float3(light, lightMix), float3(panelLight, saturate(length(panelLight) * 3)), share);
    float dye = lerp(tint, panelTint, share);
    // The resting thumb is a flat white pill. Pressure exposes the moving
    // track beneath it and brings up the rim, dispersion and caustic.
    [branch] if (material == Thumb) {
        bevel = halfMin * lerp(.84, 62.0 / 60, pressure);
        c = liquid(p, n, d, bevel, unit, force);
        c *= overhead(uv, pressure);
        float3 rest = lerp(1, float3(233, 235, 239) / 255, smoothstep(.45, 1, 1 + d / halfMin));
        c = liquidLight(lerp(rest, c, pressure), p, n, d, halfMin, bevel, pressure, source, uv.y, unit);
        return float4(saturate(c) * mask, mask + (1 - mask) * shadow);
    }
    [branch] if (material == Liquid) {
        c = liquid(p, n, d, bevel, unit, force) * overhead(uv, 1);
        c = lerp(c, dye < 0 ? 0 : 1, saturate(abs(dye)));
    } else {
        c = face(p, n, d, halfMin, dye);
        if (liquidRim) c *= overhead(uv, 1);
    }
    if (liquidRim) c = liquidLight(c, p, n, d, halfMin, bevel, 1, source, uv.y, unit);
    else c = finishFace(c, p, n, d, halfMin, source);
    float falloff = saturate(1 - length(local - contact) / clamp(max(lightExtent.x, lightExtent.y) * .9, 36, 180));
    c = lerp(c, 1, (tint < 0 ? .16 : .3) * saturate(pressure) * falloff * (1 - share));
    return float4(saturate(c) * mask, mask + (1 - mask) * shadow);
}
