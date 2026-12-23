"""What makes the machines one family. A style changes the parts (edges, bolts, bands, bricks, dirt) and the colours; the machines' own code stays the same.

edge     how round the edges are            bolt     size of bolts and nuts, smallest: bolts under this radius are left out
band     thickness of bands and straps      brick    size of bricks and other repeated stones
dirt     soot and grime                     tone     how much neighbouring bricks and planks differ in shade
colours  for all machines                   families for one kind of machine: heat, break, form, power, move, hold
Colours are linear RGB, then roughness, then metal."""
from types import SimpleNamespace as S

BASE = {
    "firebrick": ((0.36, 0.17, 0.095), 0.90, 0.0), "stone": ((0.23, 0.22, 0.205), 0.88, 0.0), "mortar": ((0.30, 0.27, 0.23), 0.95, 0.0),
    "cast_iron": ((0.085, 0.088, 0.094), 0.52, 0.75), "steel": ((0.24, 0.25, 0.26), 0.40, 0.9), "copper": ((0.55, 0.20, 0.09), 0.38, 1.0),
    "brass": ((0.60, 0.40, 0.13), 0.35, 1.0), "timber": ((0.24, 0.135, 0.065), 0.80, 0.0), "paint": ((0.045, 0.17, 0.19), 0.55, 0.0),
    "dark": ((0.012, 0.011, 0.010), 0.95, 0.0), "ore": ((0.30, 0.105, 0.050), 0.92, 0.0),        # what machines hold looks the same in every style
}

# The palette in Unreal is a picture of COLUMNS x len(FAMILIES) points: one column for each material (in the order of BASE), one row for each family.
# New ones go at the end, so that models exported earlier keep their colours.
FAMILIES = ["", "heat", "break", "form", "power", "move", "hold", "control"]
COLUMNS = 32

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
        colours={"firebrick": ((0.40, 0.25, 0.155), .85, 0), "stone": ((0.36, 0.345, 0.31), .85, 0), "steel": ((0.40, 0.40, 0.39), .34, .9)},
        families={"heat": {"cast_iron": ((0.012, 0.105, 0.052), .32, 0), "paint": ((0.62, 0.52, 0.34), .36, 0)}, "break": {"paint": ((0.020, 0.060, 0.190), .32, 0), "cast_iron": ((0.62, 0.52, 0.34), .38, 0)}}),
    # D  black iron and pale stone; heat is the only strong colour in the game
    "D": style("Ember", edge=1.2, bolt=1.2, smallest=.010, band=1.3, brick=1.25, dirt=.8, tone=.9,
        colours={"firebrick": ((0.060, 0.056, 0.056), .80, 0), "stone": ((0.27, 0.275, 0.285), .85, 0), "mortar": ((0.16, 0.16, 0.16), .95, 0), "cast_iron": ((0.018, 0.019, 0.021), .46, .5), "steel": ((0.15, 0.155, 0.165), .36, .9),
                 "copper": ((0.055, 0.052, 0.050), .38, .8), "brass": ((0.30, 0.29, 0.26), .35, 1), "timber": ((0.080, 0.066, 0.055), .80, 0), "paint": ((0.050, 0.054, 0.060), .48, 0)}),
}

def palette(name, family):
    s = STYLES[name]; return {**BASE, **s.colours, **s.families.get(family, {})}
