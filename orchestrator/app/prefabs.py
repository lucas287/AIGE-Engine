"""Reusable procedural prop prefabs for AI-authored scenes."""
import math

# name, primitive, local position, dimensions, color, roughness, metallic, collision
TEMPLATES = {
 "tree": [
  ("Trunk","cylinder",(0,1.4,0),(.42,2.8,.42),(.28,.14,.055),.95,0,True),
  ("CrownLower","sphere",(0,3,0),(2,1.8,2),(.12,.34,.10),.9,0,False),
  ("CrownUpper","sphere",(0,4,0),(1.55,1.6,1.55),(.16,.40,.12),.9,0,False)],
 "pine_tree": [
  ("Trunk","cylinder",(0,1.5,0),(.38,3,.38),(.28,.14,.055),.95,0,True),
  ("CrownLow","cone",(0,2.5,0),(2.6,2.2,2.6),(.08,.28,.10),.9,0,False),
  ("CrownMid","cone",(0,3.7,0),(2,2,2),(.10,.34,.12),.9,0,False),
  ("CrownTop","cone",(0,4.8,0),(1.3,1.8,1.3),(.12,.38,.14),.9,0,False)],
 "rock": [
  ("Core","sphere",(0,.45,0),(1.5,.9,1.2),(.34,.35,.36),.98,0,True),
  ("Ridge","sphere",(.25,.85,-.08),(.9,.65,.8),(.42,.43,.44),.98,0,False)],
 "bush": [
  ("Center","sphere",(0,.45,0),(1.25,.9,1.1),(.12,.32,.08),.92,0,False),
  ("Left","sphere",(-.42,.38,.1),(.8,.72,.8),(.16,.38,.10),.92,0,False),
  ("Right","sphere",(.42,.38,-.1),(.8,.72,.8),(.10,.29,.07),.92,0,False)],
 "crate": [
  ("Bottom","cube",(0,.12,0),(1.2,.24,1.2),(.38,.20,.08),.86,0,True),
  ("Top","cube",(0,1.08,0),(1.2,.24,1.2),(.42,.23,.09),.86,0,False),
  ("SideA","cube",(-.48,.6,0),(.18,.72,1.2),(.34,.17,.06),.86,0,True),
  ("SideB","cube",(.48,.6,0),(.18,.72,1.2),(.34,.17,.06),.86,0,True),
  ("Front","cube",(0,.6,.48),(.78,.72,.18),(.40,.21,.08),.86,0,True)],
 "barrel": [
  ("Body","cylinder",(0,.65,0),(.9,1.3,.9),(.34,.18,.07),.82,0,True),
  ("BandLow","cylinder",(0,.28,0),(.96,.10,.96),(.22,.23,.24),.48,.65,False),
  ("BandHigh","cylinder",(0,1.02,0),(.96,.10,.96),(.22,.23,.24),.48,.65,False)],
 "fence": [
  ("PostA","cube",(-1.4,.65,0),(.22,1.3,.22),(.30,.16,.06),.9,0,True),
  ("PostB","cube",(1.4,.65,0),(.22,1.3,.22),(.30,.16,.06),.9,0,True),
  ("RailLow","cube",(0,.42,0),(2.7,.18,.16),(.38,.22,.08),.9,0,True),
  ("RailHigh","cube",(0,.98,0),(2.7,.18,.16),(.38,.22,.08),.9,0,True)],
 "campfire": [
  ("StoneA","sphere",(-.55,.18,0),(.45,.3,.42),(.32,.33,.34),.98,0,False),
  ("StoneB","sphere",(.55,.18,0),(.45,.3,.42),(.36,.35,.32),.98,0,False),
  ("LogA","cube",(0,.22,0),(1.1,.16,.18),(.25,.12,.05),.92,0,False),
  ("LogB","cube",(0,.28,0),(.9,.14,.16),(.32,.16,.06),.92,0,False),
  ("Flame","cone",(0,.68,0),(.38,.9,.38),(1,.38,.04),.45,0,False)]
}

def build_prefab_parts(prefab_type: str, scale: list[float] | None = None) -> list[dict]:
    """Expand an allowlisted prefab into ordinary, editable composite parts."""
    if prefab_type not in TEMPLATES:
        raise ValueError(f"Unsupported prefab type: {prefab_type}")
    factors = scale if scale is not None else [1.0, 1.0, 1.0]
    if len(factors) != 3 or any(not math.isfinite(v) or not 0.1 <= v <= 50.0 for v in factors):
        raise ValueError("Prefab scale must contain three finite values between 0.1 and 50")
    return [{
        "name": name, "primitive": primitive,
        "position": [position[i] * factors[i] for i in range(3)],
        "rotation": [0.0, 0.0, 0.0],
        "scale": [size[i] * factors[i] for i in range(3)],
        "base_color": list(color), "roughness": roughness,
        "metallic": metallic, "collision": collision,
    } for name, primitive, position, size, color, roughness, metallic, collision in TEMPLATES[prefab_type]]
