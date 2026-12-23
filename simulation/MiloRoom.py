"""Furnished 8 x 6 m indoor course. Coordinates and dimensions are metres."""

from math import cos, sin, tau
from random import Random

from pxr import Gf, UsdGeom, UsdPhysics


class MiloRoom:
    ROOT = "/World/Room"
    # Divider centerline, thickness and (center y, clear width) of each opening.
    DIVIDER = 1.35
    THICKNESS = .14
    DOORS = ((-1.95, .90), (0., 1.10))
    PLASTER = (.79, .73, .62)
    TRIM = (.94, .89, .77)
    WALNUT = (.23, .092, .042)
    OAK = (.52, .29, .13)
    INK = (.026, .035, .043)
    SAGE = (.145, .32, .27)
    CLAY = (.64, .175, .068)
    GOLD = (.84, .46, .105)

    def __init__(self, stage):
        self.stage = stage

    def shape(self, name, pos, size, color, solid=False, rotation=None, kind=UsdGeom.Cube):
        part = kind.Define(self.stage, self.ROOT + "/" + name)
        if kind == UsdGeom.Cube:
            part.CreateSizeAttr(1)
        elif kind == UsdGeom.Sphere:
            part.CreateRadiusAttr(.5)
        else:
            part.CreateRadiusAttr(.5)
            part.CreateHeightAttr(1)
        part.AddTranslateOp().Set(Gf.Vec3d(*pos))
        if rotation:
            part.AddRotateXYZOp().Set(Gf.Vec3f(*rotation))
        part.AddScaleOp().Set(Gf.Vec3f(*size))
        part.CreateDisplayColorAttr([color])
        if solid:
            UsdPhysics.CollisionAPI.Apply(part.GetPrim())
        return part

    def build(self):
        stage = self.stage
        UsdGeom.Xform.Define(stage, self.ROOT)
        # A single smooth collision surface under the decorative flooring.
        floor = stage.GetPrimAtPath("/World/Floor")
        floor.GetAttribute("xformOp:scale").Set(Gf.Vec3f(8.32, 6.32, .05))
        floor.GetAttribute("xformOp:translate").Set(Gf.Vec3d(1., 0., -.025))
        floor.GetAttribute("primvars:displayColor").Set([self.WALNUT])
        stage.GetPrimAtPath("/World/Sky").GetAttribute("inputs:intensity").Set(690.)
        sun = stage.GetPrimAtPath("/World/Sun")
        sun.GetAttribute("inputs:intensity").Set(1550.)
        sun.GetAttribute("xformOp:rotateXYZ").Set(Gf.Vec3f(16, -18, 10))
        # High, long-lens plan view keeps the walls from obscuring Milo.
        plan = UsdGeom.Camera.Define(stage, self.ROOT + "/Plan")
        plan.AddTranslateOp().Set(Gf.Vec3d(1, 0, 32))
        plan.CreateFocalLengthAttr(90)
        plan.CreateHorizontalApertureAttr(36)
        plan.CreateVerticalApertureAttr(20.25)
        plan.CreateClippingRangeAttr((.1, 100))
        self.shell()
        self.living_room()
        self.kitchen()
        self.plant("EntryFern", .88, .94)
        self.plant("DiningFern", 1.86, 2.56)
        self.plant("SouthFern", 4., -2.59)

    def shell(self):
        box = self.shape
        rng = Random(7)
        for row in range(30):
            start = -3.
            end = start + .48 + row % 4 * .44
            col = 0
            while start < 5.:
                end = min(end, 5.)
                grain = rng.uniform(.83, 1.13)
                box(f"Floor/Board{row}_{col}", ((start + end)/2, -2.9 + row*.2, .0005),
                    (end-start-.003, .198, .001), tuple(c*grain for c in (.51, .31, .174)))
                start, end = end, end + 1.76
                col += 1

        h = 2.60
        for sign in (-1, 1):
            side = "East" if sign > 0 else "West"
            box("Walls/" + side, (1 + sign*4.07, 0, h/2), (.14, 6.28, h),
                self.PLASTER if sign > 0 else (.13, .27, .285), True)
            box("Base/" + side, (1 + sign*3.99, 0, .05), (.02, 6, .10), self.TRIM, True)
            side = "North" if sign > 0 else "South"
            box("Walls/" + side, (1, sign*3.07, h/2), (8, .14, h), self.PLASTER, True)
            box("Base/" + side, (1, sign*2.99, .05), (8, .02, .10), self.TRIM, True)

        x, t = self.DIVIDER, self.THICKNESS
        low = -3.
        for i, (y, width) in enumerate((*self.DOORS, (3., 0.))):
            high = y - width/2
            center = (low + high)/2
            box(f"Walls/Divider{i}", (x, center, h/2), (t, high-low, h), self.PLASTER, True)
            for side in (-1, 1):
                box(f"Base/Trim{i}_{side+1}", (x + side*(t/2+.01), center, .05),
                    (.02, high-low, .1), self.TRIM, True)
            if width:
                # Cut away the lintel in the plan view so Milo stays visible in transit.
                header = box(f"Doors/Header{i}", (x, y, 2.35), (t, width, .50), self.PLASTER, True)
                header.CreatePurposeAttr("guide")
                for j, edge in enumerate((high-.0405, y+width/2+.0405)):
                    box(f"Doors/Jamb{i}_{j}", (x, edge, h/2), (t+.055, .081, h+.002), self.OAK, True)
            low = y + width/2

        # Recessed-looking windows with a solid wall behind the panes.
        for i, cx in enumerate((-.95, 3.04)):
            path = f"Windows/Bay{i}/"
            box(path+"Frame", (cx, 2.96, 1.68), (2.18, .08, 1.45), self.TRIM)
            box(path+"Sill", (cx, 2.89, .94), (2.32, .22, .055), self.OAK)
            for pane in range(3):
                box(path+f"Pane{pane}", (cx + (pane-1)*.70, 2.91, 1.68),
                    (.655, .022, 1.33), (.49, .75, .88))
            for slat in range(5):
                box(path+f"Blind{slat}", (cx, 2.86, 2.33-slat*.055),
                    (2.16, .09, .018), self.TRIM, rotation=(25, 0, 0))

    def plant(self, name, x, y):
        path = "Plants/" + name + "/"
        self.shape(path+"Pot", (x, y, .19), (.39, .39, .38), self.CLAY, True, kind=UsdGeom.Cylinder)
        self.shape(path+"Rim", (x, y, .37), (.42, .42, .055), (.80, .32, .135), kind=UsdGeom.Cylinder)
        self.shape(path+"Earth", (x, y, .40), (.35, .35, .01), (.06, .03, .013), kind=UsdGeom.Cylinder)
        for i in range(13):
            a = tau * i / 13
            r = .08 + (i % 3)*.044
            self.shape(path+f"Leaf{i}", (x+r*cos(a), y+r*sin(a), .56+.045*(i%3)),
                       (.06, .13, .55), (.045, .17+.05*(i%4), .085),
                       rotation=(0, 28+10*(i%3), i*360/13), kind=UsdGeom.Sphere)

    def table(self, name, x, y, length, depth, height, wood, legs):
        box = self.shape
        box(name+"/Top", (x, y, height-.025), (length, depth, .05), wood, True)
        for i, dx in enumerate((-1, 1)):
            for j, dy in enumerate((-1, 1)):
                box(name+f"/Leg{i}_{j}", (x+dx*(length/2-.065), y+dy*(depth/2-.065),
                    (height-.05)/2), (.065, .065, height-.05), legs, True)

    def living_room(self):
        box = self.shape
        # Woven rug and border are flush visual details so the caster rolls smoothly.
        box("Rug/Weave", (-1.03, 1.46, .003), (2.85, 1.91, .004), (.14, .31, .32))
        for i, offset in enumerate((-.84, -.77, .77, .84)):
            box(f"Rug/Stripe{i}", (-1.03, 1.46+offset, .006), (2.8, .032, .002), self.TRIM)
        for i in range(10):
            box(f"Rug/Motif{i}", (-2.2+i*.26, 1.46, .006), (.14, .14, .002),
                (.28, .48, .45), rotation=(0, 0, 45))
        teal = (.047, .175, .19)
        box("Sofa/Base", (-1., 2.46, .20), (2.34, .91, .38), teal, True)
        box("Sofa/Back", (-1., 2.81, .59), (2.34, .21, .58), teal, True)
        for i in range(3):
            x = -1. + (i-1)*.67
            box(f"Sofa/Seat{i}", (x, 2.35, .43), (.65, .67, .145), (.09, .28, .30))
            box(f"Sofa/Backrest{i}", (x, 2.60, .67), (.65, .19, .42),
                (.083, .245, .27), rotation=(-9, 0, 0))
        for i, sign in enumerate((-1, 1)):
            box(f"Sofa/Arm{i}", (-1+sign*1.095, 2.42, .49), (.15, .82, .31), teal)
            box(f"Sofa/Pillow{i}", (-1+sign*.74, 2.37, .66), (.37, .19, .38),
                self.GOLD if i else self.CLAY, rotation=(-18, sign*12, sign*8))
        self.table("Coffee", -1., 1.16, 1.18, .56, .43, self.OAK, self.INK)
        for i, color in enumerate((self.SAGE, self.TRIM, self.CLAY)):
            box(f"Coffee/Book{i}", (-1.28, 1.16, .446+i*.031), (.24, .32, .031),
                color, rotation=(0, 0, 5*i))
        box("Coffee/Bowl", (-.70, 1.16, .465), (.25, .25, .084), self.TRIM, kind=UsdGeom.Sphere)
        box("Lamp/Foot", (-2.58, 2.44, .04), (.39, .39, .08), self.INK, True, kind=UsdGeom.Cylinder)
        box("Lamp/Stem", (-2.58, 2.44, .81), (.045, .045, 1.6), self.GOLD, True, kind=UsdGeom.Cylinder)
        box("Lamp/Shade", (-2.58, 2.44, 1.55), (.49, .49, .38), self.TRIM, kind=UsdGeom.Cylinder)

        box("Media/Console", (-1., -2.72, .26), (2.25, .48, .52), self.WALNUT, True)
        for i in range(4):
            box(f"Media/Door{i}", (-1.84+.56*i, -2.47, .275), (.54, .02, .43), self.OAK, True)
            box(f"Media/Pull{i}", (-1.84+.56*i, -2.45, .42), (.15, .025, .018), self.INK)
        box("Media/TV", (-1., -2.91, 1.24), (1.64, .075, .97), self.INK)
        box("Media/Screen", (-1., -2.866, 1.24), (1.59, .02, .91), (.034, .063, .096))
        box("Pouf/Base", (-1.92, -1.15, .205), (.69, .69, .41), self.CLAY, True, kind=UsdGeom.Cylinder)
        box("Pouf/Piping", (-1.92, -1.15, .378), (.70, .70, .016), self.GOLD, kind=UsdGeom.Cylinder)
        for i, color in enumerate((self.CLAY, self.GOLD, self.SAGE)):
            y = .73 - i*.74
            box(f"Art/Frame{i}", (-2.96, y, 1.52), (.065, .61, .85), self.WALNUT)
            box(f"Art/Mat{i}", (-2.92, y, 1.52), (.02, .55, .79), self.TRIM)
            box(f"Art/Print{i}", (-2.90, y, 1.63), (.016, .40, .40), color, kind=UsdGeom.Sphere)
            box(f"Art/Bar{i}", (-2.90, y, 1.30), (.015, .40, .095), self.INK)

    def kitchen(self):
        box = self.shape
        # Cabinet faces sit 4.40 m from the starting sensor. Toe kicks are recessed.
        box("Kitchen/Plinth", (4.74, .36, .06), (.46, 5.15, .12), self.INK, True)
        box("Kitchen/Units", (4.71, .36, .49), (.56, 5.15, .74), self.SAGE, True)
        box("Kitchen/Worktop", (4.67, .36, .89), (.65, 5.19, .06), self.TRIM, True)
        for i in range(8):
            y = -1.88 + .64*i
            box(f"Kitchen/Front{i}", (4.415, y, .49), (.03, .632, .73), (.18, .39, .326), True)
            box(f"Kitchen/Panel{i}", (4.397, y, .49), (.008, .53, .62), self.SAGE, True)
            box(f"Kitchen/Handle{i}", (4.37, y, .775), (.04, .20, .019), self.GOLD)
        steel = (.38, .44, .46)
        box("Kitchen/Fridge", (4.60, -2.59, .96), (.74, .69, 1.92), steel, True)
        for i, z in enumerate((.40, 1.35)):
            box(f"Kitchen/FridgeDoor{i}", (4.205, -2.59, z), (.055, .68, .74+i*.38), (.56, .62, .62), True)
            box(f"Kitchen/Grip{i}", (4.15, -2.36, z), (.06, .035, .42), self.INK, True)
        box("Kitchen/Sink", (4.66, .77, .922), (.44, .82, .012), steel)
        box("Kitchen/Basin", (4.66, .77, .930), (.39, .77, .007), (.12, .18, .19))
        box("Kitchen/Tap", (4.9, .77, 1.08), (.04, .04, .33), steel)
        box("Kitchen/Spout", (4.82, .77, 1.23), (.18, .04, .04), steel)
        box("Kitchen/Hob", (4.66, -1.19, .932), (.52, .78, .024), self.INK)
        for i in range(4):
            box(f"Kitchen/Ring{i}", (4.53+.25*(i//2), -1.36+.34*(i%2), .946),
                (.19, .19, .006), (.115, .13, .14), kind=UsdGeom.Cylinder)
        box("Kitchen/Hood", (4.72, -1.19, 1.74), (.56, .91, .13), steel)
        box("Kitchen/Flue", (4.84, -1.19, 2.10), (.29, .39, .60), steel)

        self.table("Dining", 2.88, 1.75, .88, 1.47, .76, self.OAK, self.WALNUT)
        for i in range(4):
            sign = (-1, 1)[i//2]
            x, y = 2.88 + sign*.61, 1.75+(i%2-.5)*.74
            path = f"Chair{i}"
            self.table(path, x, y, .44, .44, .45, self.GOLD, self.WALNUT)
            box(path+"/Back", (x + sign*.195, y, .64), (.045, .43, .42), self.WALNUT, True)
        box("Dining/Tray", (2.88, 1.75, .78), (.36, .36, .04), self.TRIM, kind=UsdGeom.Cylinder)
        for i, color in enumerate((self.CLAY, self.GOLD, self.SAGE)):
            box(f"Dining/Fruit{i}", (2.88+.08*cos(i*tau/3), 1.75+.08*sin(i*tau/3), .85),
                (.124, .124, .12), color, kind=UsdGeom.Sphere)
