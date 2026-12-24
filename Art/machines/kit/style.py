"""What makes the machines one family. A style changes the parts (edges, bolts, bands, bricks, dirt) and the colours; the machines' own code stays the same.

edge     how round the edges are            bolt     size of bolts and nuts, smallest: bolts under this radius are left out
band     thickness of bands and straps      brick    size of bricks and other repeated stones
dirt     soot and grime                     tone     how much neighbouring bricks and planks differ in shade
colours  for all machines                   families for one kind of machine: heat, break, form, power, move, hold, control, air, chem
Colours are linear RGB, then roughness, then metal. What each material is for: STYLE.md."""
from types import SimpleNamespace as S

# New materials go at the end: the number of a material is what the exported models carry.
BASE = {
    "firebrick": ((0.36, 0.17, 0.095), 0.90, 0.0), "stone": ((0.23, 0.22, 0.205), 0.88, 0.0), "mortar": ((0.30, 0.27, 0.23), 0.95, 0.0),
    "cast_iron": ((0.085, 0.088, 0.094), 0.52, 0.75), "steel": ((0.24, 0.25, 0.26), 0.40, 0.9), "copper": ((0.55, 0.20, 0.09), 0.38, 1.0),
    "brass": ((0.60, 0.40, 0.13), 0.35, 1.0), "timber": ((0.24, 0.135, 0.065), 0.80, 0.0), "paint": ((0.045, 0.17, 0.19), 0.55, 0.0),
    "dark": ((0.012, 0.011, 0.010), 0.95, 0.0), "ore": ((0.205, 0.080, 0.050), 0.92, 0.0),        # what machines hold looks the same in every style
    "trim": ((0.085, 0.088, 0.094), 0.50, 0.75), "belt": ((0.040, 0.031, 0.026), 0.72, 0.0), "slate": ((0.050, 0.057, 0.068), 0.42, 0.0), "porcelain": ((0.76, 0.75, 0.70), 0.16, 0.0),
    "glass": ((0.10, 0.13, 0.14), 0.06, 0.0), "lamp": ((0.74, 0.74, 0.70), 0.20, 0.0), "zinc": ((0.46, 0.48, 0.50), 0.40, 0.85), "concrete": ((0.30, 0.295, 0.28), 0.92, 0.0),
    "limestone": ((0.52, 0.49, 0.42), 0.92, 0.0), "sand": ((0.33, 0.25, 0.16), 0.95, 0.0), "rope": ((0.34, 0.26, 0.15), 0.92, 0.0), "scale": ((0.050, 0.047, 0.047), 0.62, 0.35),
    "water": ((0.015, 0.035, 0.042), 0.05, 0.0), "lime": ((0.76, 0.75, 0.71), 0.95, 0.0), "signal": ((0.05, 0.42, 0.20), 0.20, 0.0),
    "rust": ((0.092, 0.052, 0.036), 0.82, 0.20), "clay": ((0.27, 0.19, 0.13), 0.62, 0.0), "bark": ((0.085, 0.055, 0.035), 0.95, 0.0), "wood": ((0.52, 0.36, 0.19), 0.85, 0.0),
}

# The palette in Unreal is a picture of COLUMNS x ROWS points: one column for each material (in the order of BASE), one row for each family.
FAMILIES = ["", "heat", "break", "form", "power", "move", "hold", "control", "air", "chem"]          # new ones at the end, for the same reason
COLUMNS, ROWS = 32, 16
SPECIAL = {"belt": 1.0, "lamp": 0.5, "signal": 0.5}          # materials that do something of their own: a belt's surface runs, a lamp can be lit

def style(title, edge=1.0, bolt=1.0, smallest=0.0, band=1.0, brick=1.0, dirt=1.0, tone=1.0, colours=None, families=None):
    return S(title=title, edge=edge, bolt=bolt, smallest=smallest, band=band, brick=brick, dirt=dirt, tone=tone, colours=colours or {}, families=families or {})

STYLES = {
    # A  true to a real workshop: fine edges, many small bolts, bare metal, soot
    "A": style("Workshop", dirt=1.15),
    # B  the same materials, built heavier: round edges, few big bolts, thick bands, large bricks, cleaner
    "B": style("Sturdy", edge=2.1, bolt=1.75, smallest=.0125, band=1.9, brick=1.45, dirt=.60, tone=1.25,
        colours={"firebrick": ((0.44, 0.19, 0.095), .85, 0), "stone": ((0.30, 0.285, 0.26), .85, 0), "cast_iron": ((0.11, 0.115, 0.125), .50, .55), "timber": ((0.33, 0.18, 0.08), .78, 0)}),
    # C  enamel paint, one colour for each kind of work, cream and brass against it. Red, orange and yellow are kept for heat, so paint is never mistaken for a glow
    "C": style("Enamel", edge=1.4, bolt=1.3, smallest=.010, band=1.35, brick=1.15, dirt=.45, tone=.8,
        colours={"firebrick": ((0.40, 0.25, 0.155), .85, 0), "stone": ((0.36, 0.345, 0.31), .85, 0), "steel": ((0.40, 0.40, 0.39), .34, .9), "trim": ((0.62, 0.52, 0.34), .36, 0), "timber": ((0.195, 0.135, 0.085), .80, 0)},
        families={
            "heat": {"paint": ((0.012, 0.105, 0.052), .32, 0)},        # bottle green    fires and furnaces
            "break": {"paint": ((0.020, 0.060, 0.190), .32, 0)},       # royal blue      crushing, sorting
            "form": {"paint": ((0.075, 0.032, 0.100), .32, 0)},        # plum            pressing, cutting, putting together
            "power": {"paint": ((0.014, 0.015, 0.018), .24, 0)},       # black           engines, generators, wires
            "move": {"paint": ((0.105, 0.300, 0.300), .36, 0)},        # pale turquoise  belts, pumps, pipes, ropes
            "hold": {"paint": ((0.130, 0.160, 0.200), .38, 0)},        # slate gray      crates, bins, tanks
            "control": {"paint": ((0.42, 0.45, 0.46), .34, 0)},        # light gray      switches and gauges
            "air": {"paint": ((0.50, 0.62, 0.68), .34, 0)},            # ice             fans, vents, all that carries heat away
            "chem": {"paint": ((0.120, 0.135, 0.045), .34, 0)}}),      # olive           reactors, columns, cells: one stuff becomes another
    # D  black iron and pale stone; heat is the only strong colour in the game
    "D": style("Ember", edge=1.2, bolt=1.2, smallest=.010, band=1.3, brick=1.25, dirt=.8, tone=.9,
        colours={"firebrick": ((0.060, 0.056, 0.056), .80, 0), "stone": ((0.27, 0.275, 0.285), .85, 0), "mortar": ((0.16, 0.16, 0.16), .95, 0), "cast_iron": ((0.018, 0.019, 0.021), .46, .5), "trim": ((0.018, 0.019, 0.021), .46, .5), "steel": ((0.15, 0.155, 0.165), .36, .9),
                 "copper": ((0.055, 0.052, 0.050), .38, .8), "brass": ((0.30, 0.29, 0.26), .35, 1), "timber": ((0.080, 0.066, 0.055), .80, 0), "paint": ((0.050, 0.054, 0.060), .48, 0)}),
}

def palette(name, family):
    s = STYLES[name]; return {**BASE, **s.colours, **s.families.get(family, {})}

FROM, TO = .7, 1.0          # icicles: the frost at which they begin to grow, and at which they are full length. The kit, the material in Unreal and the game (from the .json) go by these
