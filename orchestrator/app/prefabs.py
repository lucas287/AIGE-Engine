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
  ("Flame","cone",(0,.68,0),(.38,.9,.38),(1,.38,.04),.45,0,False)],
 "house": [
  ("Floor","cube",(0,.12,0),(4,.24,3),(.38,.29,.20),.9,0,True),
  ("WallBack","cube",(0,1.35,-1.4),(4,2.5,.2),(.62,.43,.27),.92,0,True),
  ("WallLeft","cube",(-1.9,1.35,0),(.2,2.5,3),(.58,.39,.24),.92,0,True),
  ("WallRight","cube",(1.9,1.35,0),(.2,2.5,3),(.58,.39,.24),.92,0,True),
  ("RoofA","cube",(-.95,2.8,0),(2.2,.22,3.4),(.30,.16,.10),.85,0,True),
  ("RoofB","cube",(.95,2.8,0),(2.2,.22,3.4),(.30,.16,.10),.85,0,True)],
 "watchtower": [
  ("Base","cube",(0,.15,0),(2.6,.3,2.6),(.32,.22,.12),.9,0,True),
  ("LegA","cube",(-.9,2,-.9),(.22,4,.22),(.30,.17,.07),.9,0,True),
  ("LegB","cube",(.9,2,-.9),(.22,4,.22),(.30,.17,.07),.9,0,True),
  ("LegC","cube",(-.9,2,.9),(.22,4,.22),(.30,.17,.07),.9,0,True),
  ("LegD","cube",(.9,2,.9),(.22,4,.22),(.30,.17,.07),.9,0,True),
  ("Platform","cube",(0,4,0),(3,.25,3),(.42,.27,.13),.9,0,True),
  ("Roof","cone",(0,5,0),(3.4,1.8,3.4),(.26,.12,.06),.85,0,False)],
 "bridge": [
  ("Deck","cube",(0,.25,0),(6,.3,2.4),(.38,.25,.12),.9,0,True),
  ("RailLeft","cube",(0,.9,-1.05),(6,.12,.12),(.28,.16,.06),.9,0,True),
  ("RailRight","cube",(0,.9,1.05),(6,.12,.12),(.28,.16,.06),.9,0,True),
  ("PostA","cube",(-2.7,.65,-1.05),(.16,.8,.16),(.28,.16,.06),.9,0,True),
  ("PostB","cube",(2.7,.65,-1.05),(.16,.8,.16),(.28,.16,.06),.9,0,True),
  ("PostC","cube",(-2.7,.65,1.05),(.16,.8,.16),(.28,.16,.06),.9,0,True),
  ("PostD","cube",(2.7,.65,1.05),(.16,.8,.16),(.28,.16,.06),.9,0,True)],
 "tent": [
  ("Floor","cube",(0,.08,0),(3.2,.16,4.2),(.34,.25,.15),.96,0,True),
  ("Canvas","cone",(0,1.45,0),(3.5,2.9,4.5),(.22,.34,.17),.88,0,False),
  ("EntranceFlap","cube",(0,.72,1.92),(.95,1.35,.10),(.16,.25,.13),.9,0,False),
  ("RidgePole","cylinder",(0,1.85,0),(.10,3.7,.10),(.30,.18,.08),.9,0,True)],
 "well": [
  ("StoneBase","cylinder",(0,.45,0),(1.8,.9,1.8),(.42,.43,.40),.98,0,True),
  ("Water","cylinder",(0,.88,0),(1.25,.08,1.25),(.08,.20,.28),.35,0,False),
  ("PostLeft","cube",(-.85,1.7,0),(.16,2.4,.16),(.30,.18,.08),.9,0,True),
  ("PostRight","cube",(.85,1.7,0),(.16,2.4,.16),(.30,.18,.08),.9,0,True),
  ("CrossBeam","cube",(0,2.85,0),(2.0,.18,.2),(.28,.16,.07),.9,0,True),
  ("Roof","cone",(0,3.25,0),(2.3,.8,2.3),(.34,.18,.08),.9,0,False)],
 "forge": [
  ("StoneBase","cube",(0,.35,0),(2.4,.7,2.0),(.30,.30,.29),.98,0,True),
  ("Hearth","cube",(0,.82,.35),(1.3,.28,1.0),(.16,.15,.13),.95,0,True),
  ("Chimney","cube",(0,1.75,-.65),(.8,2.0,.8),(.28,.27,.25),.96,0,True),
  ("AnvilBase","cube",(1.0,.95,.45),(.55,.65,.55),(.20,.21,.23),.65,.55,True),
  ("AnvilTop","cube",(1.0,1.32,.45),(.9,.16,.42),(.34,.35,.37),.5,.7,True),
  ("CoalGlow","sphere",(0,1.02,.35),(.55,.18,.55),(.95,.22,.035),.45,0,False)],
 "gate": [
  ("PostLeft","cube",(-2,1.5,0),(.45,3,.5),(.30,.18,.08),.9,0,True),
  ("PostRight","cube",(2,1.5,0),(.45,3,.5),(.30,.18,.08),.9,0,True),
  ("Header","cube",(0,3.0,0),(4.5,.5,.65),(.26,.15,.06),.9,0,True),
  ("GateLeaf","cube",(0,1.35,.12),(3.5,2.3,.18),(.38,.22,.09),.9,0,True),
  ("Brace","cube",(0,1.35,.0),(.18,2.0,.24),(.25,.14,.05),.9,0,False)],
 "wooden_cart": [
  ("Bed","cube",(0,.85,0),(2.2,.25,1.35),(.34,.18,.07),.9,0,True),
  ("SideLeft","cube",(0,1.35,-.62),(2.2,.85,.12),(.40,.22,.09),.9,0,True),
  ("SideRight","cube",(0,1.35,.62),(2.2,.85,.12),(.40,.22,.09),.9,0,True),
  ("Front","cube",(-1.04,1.35,0),(.12,.85,1.25),(.40,.22,.09),.9,0,True),
  ("Back","cube",(1.04,1.35,0),(.12,.85,1.25),(.40,.22,.09),.9,0,True),
  ("Axle","cylinder",(0,.55,0),(.12,1.8,.12),(.22,.16,.06),.8,.1,True,(1.5708,0,0)),
  ("WheelLeft","cylinder",(0,.55,-.92),(.9,.22,.9),(.18,.12,.05),.85,0,True,(1.5708,0,0)),
  ("WheelRight","cylinder",(0,.55,.92),(.9,.22,.9),(.18,.12,.05),.85,0,True,(1.5708,0,0))],
 "wall": [
  ("Core","cube",(0,1,0),(4,2,.35),(.48,.34,.22),.94,0,True),
  ("Cap","cube",(0,2.08,0),(4.2,.18,.48),(.36,.25,.16),.9,0,True)],
 "path": [
  ("RoadSurface","cube",(0,.06,0),(8,.12,2.2),(.34,.27,.17),.98,0,True)]
}

def build_prefab_parts(prefab_type: str, scale: list[float] | None = None) -> list[dict]:
    """Expand an allowlisted prefab into ordinary, editable composite parts."""
    if prefab_type not in TEMPLATES:
        raise ValueError(f"Unsupported prefab type: {prefab_type}")
    factors = scale if scale is not None else [1.0, 1.0, 1.0]
    if (not isinstance(factors, (list, tuple)) or len(factors) != 3
            or any(isinstance(value, bool) or not isinstance(value, (int, float))
                   or not math.isfinite(value) or not 0.1 <= value <= 50.0
                   for value in factors)):
        raise ValueError("Prefab scale must contain three finite values between 0.1 and 50")
    # Normalize floating-point artifacts so serialized scene values are stable.
    scaled = lambda values: [round(values[i] * factors[i], 6) for i in range(3)]
    parts = []
    for template in TEMPLATES[prefab_type]:
        name, primitive, position, size, color, roughness, metallic, collision, *extra = template
        rotation = extra[0] if extra else (0.0, 0.0, 0.0)
        parts.append({
            "name": name, "primitive": primitive,
            "position": scaled(position),
            "rotation": list(rotation),
            "scale": scaled(size),
            "base_color": list(color), "roughness": roughness,
            "metallic": metallic, "collision": collision,
        })
    return parts
