// The look of frost on a machine. unreal/material.py puts this text into the code of M_Machine, after soot and before heat.
// Made and tested outside Unreal first, on the exported crusher, kiln, press, bloomery, steam engine and water intake: docs/specs/004/*.jpg
//
// Uses from SHADE     c (paint, after soot), n (soft noise, 0 to 1), rough, metal, Clean, FrostK, Frost, rib, OutRoughness, OutMetallic
//                     WorldN  the surface normal in the world's axes
//                     PosX, PosY, TurnX, TurnY   how far the place (cm) and the normal change from one pixel to the next, in the world's axes; taken before the branch, as gradients are not allowed inside
// Inputs              FrostTex   T_Frost.png as a texture object, linear, not compressed, repeating, with mips
//                     Cm         local position in cm, shifted per instance like Noise
//                     LocalN     the surface normal in the same space as Cm
//                     Up         the world normal's z
//                     Facing     dot(world normal, direction to the camera)
//                     Depth      metres from the camera
// Output              OutHeight  metres of ice on the surface, 0 without frost; SHADE makes a bump of it, which fades out by 7 m
//                     Moonlit    light to add to what glows: how the frost looks by moonlight
#define FROST_LOCAL(v) DFMultiplyVector(v, GetWorldToInstanceDF(Parameters))
BRANCH
if (Frost > 0.001) {
  float far = saturate((Depth - 1.0) / 15.0), rim = pow(1.0 - saturate(Facing), 3.0);                  // crystals show close by, from 16 m on they are too small to see
  float3 T = 0.5;
  BRANCH
  if (far < 1.0) {                                                                                     // seen from three sides, those that count; the picture repeats every 17 cm
    float3 w = LocalN * LocalN; w *= w; w /= w.x + w.y + w.z; float3 p = Cm / 17.0, px = FROST_LOCAL(PosX) / 17.0, py = FROST_LOCAL(PosY) / 17.0;
    T = Texture2DSampleGrad(FrostTex, FrostTexSampler, p.yz, px.yz, py.yz).rgb * w.x + Texture2DSampleGrad(FrostTex, FrostTexSampler, p.xz, px.xz, py.xz).rgb * w.y + Texture2DSampleGrad(FrostTex, FrostTexSampler, p.xy, px.xy, py.xy).rgb * w.z;
  }
  float bend = length(abs(TurnX) + abs(TurnY)) / max(length(abs(PosX) + abs(PosY)) / 100.0, 1e-5);       // how sharply the surface turns, radians a metre: bevels, bolts, thin rods
  float edge = smoothstep(12.0, 55.0, bend) * (1.0 - smoothstep(30.0, 60.0, Depth));
  float load = Frost * FrostK * (0.80 + 0.20 * Clean) * (1.0 - 0.5 * rib);                             // less in sheltered corners and on the ribs of a belt
  float ice = saturate(load * (1.0 + 0.25 * saturate(Up)) + (0.5 - T.r) * 0.88 * (1.0 - far) * load * (1.15 - load));
  float settled = smoothstep(0.20, 0.85, Up + (T.g - 0.5) * 0.40 * (1.0 - far)) * smoothstep(0.10, 0.80, load);          // white where it lies, on top
  float thick = smoothstep(0.60, 1.0, load);                                                           // from 0.6 on it grows from a veil into a cover that is the same on brick, iron and copper: a machine whose parts all shine through in their own pale colours looks painted, not frozen
  float veil = (0.54 + 0.37 * thick) * pow(ice, 0.75) + ((0.16 + 0.30 * thick) * (T.g - 0.5) * (1.0 - far) + 0.22 * thick * (n - 0.5)) * ice + (0.28 * rim + 0.42 * edge) * smoothstep(0.0, 0.45, load);      // n: soft clouds a hand wide and larger
  float f = saturate(max(veil, settled * 0.94));
  float white = saturate(settled + 0.7 * edge + 0.4 * rim + 0.35 * thick * smoothstep(0.42, 0.72, n)); float3 rime = lerp(float3(0.22, 0.46, 0.84), float3(0.78, 0.90, 1.00), white);     // thin frost is blue, thick frost white, in soft patches too. Far bluer than ice is: the game's sun is warm, and under it white looks like cream and a pale blue like white
  // The moon's light is blue itself, and under it a blue frost is a coat of dark blue paint. The colour can't follow the hour: beside a lamp a white frost looks like whitewash by night too.
  // So only the moon's light finds a paler frost: what that would give back more is added as light of its own, a few hundredths of what a lamp gives. The moon is the sky's second light; the showroom has none.
  float3 moon = (ResolvedView.AtmosphereLightIlluminanceOnGroundPostTransmittance[1].rgb * 0.6 * saturate(dot(WorldN, ResolvedView.AtmosphereLightDirection[1].xyz)) + ResolvedView.AtmosphereLightIlluminanceOnGroundPostTransmittance[1].b * float3(0.085, 0.145, 0.40)) / PI;
  Moonlit = f * max(0, lerp(float3(0.66, 0.78, 0.90), float3(0.94, 0.97, 1.00), white) - rime) * moon;
  c = lerp(sqrt(c), sqrt(rime), f); c *= c;                                                            // mixed as the eye sees it: half frost looks half white on dark paint too
  float dull = smoothstep(0.0, 0.35, load); OutRoughness = lerp(lerp(rough, 0.84, dull), 0.25, T.b * ice * (1.0 - far)); OutMetallic = metal * (1.0 - 0.95 * dull);      // enamel and steel go matt, a few crystals glitter
  OutHeight = (settled * 0.0010 + T.g * 0.0006 * ice) * (1.0 - saturate(Depth / 7.0));
}
