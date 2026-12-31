"""Draws media/guide: the controls, what is on the screen, and how to get and fit it all, for the README and the Nexus page.

    python3 art/guide.py        needs resvg and the Fira Sans Condensed font

art/guide has the pieces of the screen, cut from what tests/run.sh has the plugin itself draw (build-tests/pictures).
"""
import base64, html, pathlib, subprocess

ROOT = pathlib.Path(__file__).resolve().parent.parent
WIDE = 1800
BONE, INK, RUST, GREEN, AMBER = "#d8ccb6", "#2a211a", "#6e2c17", "#8fcf4e", "#ff9a26"
MODES = {"green": ("#0d2409", "#b6f06a"), "white": ("#101010", "#f2f2f2"), "black": ("#f2f2f2", "#101010")}

DEFS = f"""<filter id="rough" x="-10%" y="-20%" width="120%" height="140%"><feTurbulence type="fractalNoise" baseFrequency="0.012 0.05" numOctaves="4" seed="7" result="n"/>
<feDisplacementMap in="SourceGraphic" in2="n" scale="34" xChannelSelector="R" yChannelSelector="G"/></filter>
<filter id="torn" x="-3%" y="-3%" width="106%" height="106%"><feTurbulence type="fractalNoise" baseFrequency="0.03" numOctaves="4" seed="11" result="n"/>
<feDisplacementMap in="SourceGraphic" in2="n" scale="13" xChannelSelector="R" yChannelSelector="G"/></filter>
<filter id="wear" x="-5%" y="-5%" width="110%" height="110%"><feTurbulence type="fractalNoise" baseFrequency="0.05" numOctaves="4" seed="3"/>
<feColorMatrix values="0 0 0 0 0  0 0 0 0 0  0 0 0 0 0  0 0 0 -9 6.9" result="m"/><feComposite in="SourceGraphic" in2="m" operator="in"/></filter>
<filter id="stain" x="0" y="0" width="100%" height="100%"><feTurbulence type="fractalNoise" baseFrequency="0.006 0.009" numOctaves="5" seed="21"/>
<feColorMatrix values="0 0 0 0 .36  0 0 0 0 .22  0 0 0 0 .10  0 0 0 2.6 -1.15"/><feComposite in2="SourceGraphic" operator="in"/></filter>
<radialGradient id="night" cx="50%" cy="30%" r="90%"><stop offset="0" stop-color="#33443a"/><stop offset=".6" stop-color="#1a241e"/><stop offset="1" stop-color="#0a0e0c"/></radialGradient>
{"".join(f'<linearGradient id="{k}"><stop offset="0" stop-color="{a}"/><stop offset="1" stop-color="{b}"/></linearGradient>' for k, (a, b) in MODES.items())}
<linearGradient id="red"><stop offset="0" stop-color="#151515"/><stop offset=".6" stop-color="#9a9a9a"/><stop offset=".72" stop-color="#d2301c"/><stop offset="1" stop-color="#ff5a30"/></linearGradient>
<linearGradient id="iron"><stop offset="0" stop-color="#1b0b33"/><stop offset=".35" stop-color="#8f2352"/><stop offset=".7" stop-color="#ff9a26"/><stop offset="1" stop-color="#fff6c8"/></linearGradient>
<linearGradient id="both"><stop offset="0" stop-color="#0d2409"/><stop offset=".62" stop-color="#8fcf4e"/><stop offset=".68" stop-color="#ff9a26"/><stop offset="1" stop-color="#ffd84a"/></linearGradient>"""


def text(x, y, said, size=34, fill=BONE, weight=500, anchor="start", spacing=0, more=""):
    """Lines of it, one under the other; *words* so marked are heavy."""
    lines = []
    for i, line in enumerate(said.split("\n")):
        runs = "".join(f'<tspan font-weight="{800 if j % 2 else weight}">{html.escape(run)}</tspan>' for j, run in enumerate(line.split("*")) if run)
        lines.append(f'<text x="{x}" y="{y + i * size * 1.26:.0f}" font-family="Fira Sans Condensed" font-size="{size}" fill="{fill}" text-anchor="{anchor}" letter-spacing="{spacing}" xml:space="preserve" {more}>{runs}</text>')
    return "".join(lines)


def band(title, note, y=40):
    return (f'<rect x="-60" y="{y}" width="{WIDE + 120}" height="124" fill="{RUST}" opacity=".9" filter="url(#rough)"/>'
            + text(70, y + 96, title, 104, weight=900, spacing=5, more='filter="url(#wear)"') + text(WIDE - 70, y + 78, note, 34, weight=600, anchor="end"))


def paper(x, y, w, h):
    sheet = f'<rect x="{x}" y="{y}" width="{w}" height="{h}"'
    return f'{sheet} fill="#000" opacity=".45" transform="translate(7 11)" filter="url(#torn)"/>{sheet} fill="#cfc09f" filter="url(#torn)"/>{sheet} fill="#000" filter="url(#stain)" opacity=".5"/>'


def panel(x, y, w, h, title, colour):
    return (f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="6" fill="#0b0f0d" opacity=".72"/><rect x="{x}" y="{y}" width="{w}" height="8" fill="{colour}"/>'
            + text(x + 34, y + 66, title, 44, colour, 900, spacing=3))


def key(x, y, name, colour=None, w=78, h=78):
    """A key cap: of a colour if the mod uses it, else only its outline."""
    if colour is None:
        return f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="10" fill="#b9a983" fill-opacity=".55" stroke="{INK}" stroke-opacity=".35" stroke-width="2"/>' + text(x + w / 2, y + h / 2 + 10, name, 27, "#6b5a45", 500, "middle")
    size = 40 if len(name) < 3 else 29
    return (f'<rect x="{x}" y="{y + 5}" width="{w}" height="{h}" rx="10" fill="#14100c"/><rect x="{x}" y="{y}" width="{w}" height="{h - 4}" rx="10" fill="{colour}" stroke="#14100c" stroke-width="3"/>'
            f'<rect x="{x + 6}" y="{y + 5}" width="{w - 12}" height="{h - 20}" rx="7" fill="#fff" opacity=".2"/>' + text(x + w / 2, y + h / 2 + size * .3, name, size, "#14100c", 800, "middle"))


def wheel(x, y, h, colour):
    """The mouse, with its wheel."""
    w = h * .62
    return (f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{w / 2}" fill="#b9a983" fill-opacity=".9" stroke="{INK}" stroke-width="{max(2, h / 70):.1f}"/><path d="M{x} {y + h * .4}h{w}M{x + w / 2} {y}v{h * .4}" stroke="{INK}" stroke-width="{max(2, h / 90):.1f}"/>'
            f'<rect x="{x + w * .39}" y="{y + h * .1}" width="{w * .22}" height="{h * .24}" rx="{w * .11}" fill="{colour}" stroke="#14100c" stroke-width="3"/>')


def picture(path, x, y, w, h, view=""):
    """`view` is the part of a 3840 x 1600 screenshot to show, as a viewBox; without it the middle."""
    kind = "png" if path.endswith("png") else "jpeg"
    data = base64.b64encode((ROOT / path).read_bytes()).decode()
    size = 'width="3840" height="1600"' if view else f'width="{w}" height="{h}"'
    return (f'<svg x="{x}" y="{y}" width="{w}" height="{h}" {f'viewBox="{view}" preserveAspectRatio="xMidYMid slice"' if view else ""}><image {size} preserveAspectRatio="xMidYMid slice" xlink:href="data:image/{kind};base64,{data}"/></svg>'
            f'<rect x="{x}" y="{y}" width="{w}" height="{h}" fill="none" stroke="{BONE}" stroke-opacity=".55" stroke-width="3"/>')


def spot(x, y, n, colour=AMBER):
    return f'<circle cx="{x}" cy="{y}" r="27" fill="{colour}" stroke="#14100c" stroke-width="4"/>' + text(x, y + 13, str(n), 37, "#14100c", 900, "middle")


def draw(name, tall, body):
    svg = (f'<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" viewBox="0 0 {WIDE} {tall}" width="{WIDE}" height="{tall}"><defs>{DEFS}</defs>'
           f'<rect width="{WIDE}" height="{tall}" fill="url(#night)"/>{body}</svg>')
    out = ROOT / "media/guide" / f"{name}.png"
    subprocess.run(["resvg", "-", str(out)], input=svg.encode(), check=True)


def controls():
    out = [band("CONTROLS", "N, Backspace, [ ] , and . can be changed in FCSE's mod menu."), paper(60, 200, 1680, 440)]
    unit, left, top = 88, 112, 246
    rows = [[(c, 1) for c in "`1234567890-="] + [("Backspace", 2)], [("Tab", 1.5)] + [(c, 1) for c in "QWERTYUIOP[]"] + [("\\", 1.5)],
            [("Caps", 1.75)] + [(c, 1) for c in "ASDFGHJKL;'"] + [("Enter", 2.25)], [("Shift", 2.25)] + [(c, 1) for c in "ZXCVBNM,./"] + [("Shift", 2.75)]]
    colours = {**dict.fromkeys(["N", "[", "]", "Backspace"], GREEN), **dict.fromkeys([",", ".", "4", "R"], AMBER), "Shift": "#f1e6cf"}
    for r, row in enumerate(rows):
        at = left
        for name, w in row:
            out.append(key(at, top + r * unit, name, colours.get(name), w * unit - 10))
            at += w * unit
    out.append(wheel(1497, 268, 300, GREEN))

    def lines(x, y, rows, colour):
        for i, (keys, said) in enumerate(rows):
            at, middle = x, y + i * 98
            for name in keys:
                if name in ("+", "or", "hold", "then"):
                    out.append(text(at + 2, middle + 49, name, 29, BONE, 600))
                    at += {"+": 26, "or": 40, "hold": 64, "then": 66}[name]
                elif name == "wheel":
                    out.append(wheel(at, middle, 70, colour))
                    at += 54
                else:
                    w = {"Shift": 92, "Backspace": 148}.get(name, 66)
                    out.append(key(at, middle, name, "#f1e6cf" if name == "Shift" else colour, w, 68))
                    at += w + 10
            out.append(text(x + 330, middle + (46 if "\n" not in said else 27), said, 33))

    out.append(panel(60, 690, 825, 608, "GOGGLES", GREEN))
    lines(94, 790, [(["N"], "*Down* over your eyes, or back *up*"), (["hold", "N", "+", "wheel"], "*Choose* another pair;\nlet go of N to put it on"), (["hold", "N", "+", "Backspace"], "*Drop* the pair you chose"),
                    (["[", "or", "]"], "*Previous* or *next* mode;\nhold to keep going"), (["Shift", "+", "[", "or", "]"], "*Darker* or *brighter*")], GREEN)
    out.append(panel(915, 690, 825, 608, "SIGHT OR MODULE ON YOUR GUN", AMBER))
    lines(949, 790, [(["hold", "R", "then", "4"], "*Fit* it; press 4 again for the\nnext one, or for none"), ([",", "or", "."], "Thermal: *white hot* or *black hot*"), (["Shift", "+", ",", "or", "."], "*Darker* or *brighter*")], AMBER)
    out.append(text(949, 1136, "R is your reload key, held until Weapon Customization's\nmenu opens. These work with goggles on or off.", 31, "#a99c86"))

    out.append(panel(60, 1330, 1680, 222, "MODES", BONE))
    for i, (fill, said) in enumerate([("green", "Night vision"), ("white", "White hot"), ("black", "Black hot"), ("red", "Red hot"), ("iron", "Ironbow"), ("both", "Both at once")]):
        x = 300 + i * 236
        out.append(f'<rect x="{x}" y="1360" width="212" height="46" fill="url(#{fill})" stroke="{BONE}" stroke-width="2"/>' + text(x + 106, 1446, said, 31, BONE, 700, "middle"))
    out.append(text(94, 1516, "The *X200xp* and *Renegade-320* have the four heat modes, the *AN/PSQ-20* has all six. The other goggles have night vision only.", 31, "#c8bba3"))
    draw("controls", 1592, "".join(out))


def screen():
    out = [band("ON SCREEN", "What the game shows you, and what it means.")]
    out += [paper(60, 200, 1010, 800), picture("art/guide/picker.jpg", 136, 240, 456, 720)]
    out.append(text(638, 292, "HOLD N", 50, RUST, 900, spacing=3))
    for y, n, said in ((348, 1, "The goggles you carry."), (452, 2, "Turn the mouse wheel\nto move the bar. Let go\nof N and your hand puts\nthat pair on."), (702, 3, "Backspace drops the\npair under the bar. Pick\nit up like any item.")):
        out += [spot(666, y + 10, n), text(708, y + 22, said, 34, INK)]
    out += [spot(106, 288, 1), spot(106, 854, 2), spot(106, 930, 3)]

    out += [panel(1100, 200, 640, 385, "PICKING UP", GREEN), picture("art/guide/name.jpg", 1134, 296, 572, 92)]
    out.append(text(1134, 440, "Look at a pair in the crate or on the\nground and its name appears below\nthe hand icon.", 33))
    out += [panel(1100, 615, 640, 385, "FITTING", AMBER), picture("art/guide/prompt.jpg", 1134, 711, 572, 92)]
    out.append(text(1134, 855, "With Weapon Customization's menu\nopen, this line says what is on the\ngun. Press 4 to change it.", 33))

    for x, (path, view), title, said, colour in ((60, ("media/screenshots/1-night-vision-pvs7d.jpg", ""), "THROUGH THE GOGGLES", "You look through that model's eyepieces, so the\nsides stay dark, as they do in real goggles.", GREEN),
                                         (915, ("media/screenshots/4-thermal-sight-black-hot.jpg", "1230 430 1360 755"), "THROUGH A SIGHT", "Only the sight's screen shows heat. Your shots\nland on its reticle.", AMBER)):
        out += [panel(x, 1030, 825, 640, title, colour), picture(path, x + 34, 1126, 757, 420, view), text(x + 34, 1598, said, 33)]
    draw("screen", 1710, "".join(out))


def fitting():
    out = [band("GETTING STARTED", "From the arms dealer to your eyes and your rifle.")]

    def step(x, y, n, colour, title, said, art):
        out.append(f'<rect x="{x}" y="{y}" width="500" height="380" fill="#121815" stroke="{BONE}" stroke-opacity=".35" stroke-width="2"/>')
        out.append(art(x, y) + spot(x + 34, y + 34, n, colour) + text(x + 24, y + 262, title, 38, colour, 900, spacing=2) + text(x + 24, y + 306, said, 31))

    shown = lambda path: lambda x, y: picture(path, x + 2, y + 2, 496, 212)
    press = lambda x, y: key(x + 202, y + 62, "N", colour, 96, 96)
    fit = lambda x, y: text(x + 74, y + 122, "hold", 34) + key(x + 150, y + 62, "R", colour, 96, 96) + text(x + 262, y + 122, "then", 34) + key(x + 342, y + 62, "4", colour, 96, 96)

    def shop(x, y):
        return (f'<g transform="translate({x + 160} {y + 34})"><rect width="180" height="124" rx="8" fill="#8d8163" stroke="{INK}" stroke-width="5"/><rect x="16" y="14" width="148" height="90" fill="#0d2409"/>'
                f'<path d="M34 38h72M34 56h104M34 74h52" stroke="{GREEN}" stroke-width="7"/><path d="M116 76l12-14h16l12 14-20 20z" fill="#cfe9ff"/><path d="M66 126h48l8 20H58z" fill="#6f654c" stroke="{INK}" stroke-width="4"/><rect x="-14" y="148" width="208" height="22" rx="5" fill="#8d8163" stroke="{INK}" stroke-width="4"/></g>')

    def crate(x, y):
        slats = "".join(f'<rect x="0" y="{58 + 38 * i}" width="230" height="34" fill="#7a5a34" stroke="#2b1d10" stroke-width="4"/>' for i in range(3))
        return (f'<g transform="translate({x + 135} {y + 26})"><path d="M0 56L30 6H260L230 56z" fill="#1c140c" stroke="#2b1d10" stroke-width="4"/><path d="M30 6L52 -14H282L260 6z" fill="#8d6a3f" stroke="#2b1d10" stroke-width="4"/><path d="M230 58L260 8V118L230 172z" fill="#5c4326" stroke="#2b1d10" stroke-width="4"/>'
                f'{slats}<rect x="12" y="58" width="24" height="110" fill="#8d6a3f" stroke="#2b1d10" stroke-width="3"/><rect x="194" y="58" width="24" height="110" fill="#8d6a3f" stroke="#2b1d10" stroke-width="3"/></g>')

    rows = [("GOGGLES", GREEN, "", [("BUY", "Use the arms dealer's computer.\n10 to 90 diamonds.", shop), ("COLLECT", "They wait in the open crate\non the armoury floor.", crate), ("WEAR", "Press N. Your hand swings\nthem down.", press)]),
            ("SIGHTS", AMBER, "Need the Scope Modules file, Aiming Overhaul and Weapon Customization", [("HOLO SIGHT KIT", "Weapon Customization's kit for\nthat gun's side comes first.", shop), ("BUY THE SIGHT", "Thermal or night vision.\n20 to 50 diamonds.", shown("media/models/sights.jpg")), ("FIT", "Hold reload, then press 4.\nPress it again for the next.", fit)]),
            ("SCOPE MODULES", AMBER, "Need the same", [("SCOPED GUN", "Any gun below with its\nscope on.", None), ("BUY THE MODULE", "Night vision for 30 diamonds,\nthermal for 55.", shown("media/models/module_thermal.jpg")), ("FIT", "Hold reload, then press 4. It\nclamps on before the scope.", fit)])]

    def scope(x, y):
        return (f'<g transform="translate({x + 95} {y + 60})" stroke="{INK}" stroke-width="4"><path d="M0 22L56 30V74L0 82zM56 34H214V70H56zM214 28L310 8V96L214 76z" fill="#59604f"/><rect x="112" y="8" width="44" height="28" fill="#3c4236"/><path d="M84 72h28v26H84zM176 72h28v26h-28z" fill="#3c4236"/><rect x="40" y="98" width="216" height="16" fill="#2c312a"/><path d="M310 8q16 44 0 88z" fill="{GREEN}"/></g>')

    y = 200
    for title, colour, needs, steps in rows:
        out.append(text(70, y + 44, title, 46, colour, 900, spacing=3) + text(1730, y + 42, needs, 31, "#c8bba3", anchor="end"))
        for i, (name, said, art) in enumerate(steps):
            step(70 + i * 580, y + 68, i + 1, colour, name, said, art or scope)
            if i < 2:
                out.append(f'<path d="M{584 + i * 580} {y + 238}h28v-20l34 40-34 40v-20h-28z" fill="{colour}"/>')
        y += 490
    out.append(paper(60, y + 6, 1680, 330))
    for i, (what, guns) in enumerate((("NATO sights", "AR-16, FAL, G3, M249, MP5, SPAS-12, Homeland 37"), ("Warsaw Pact sights", "AK-47"), ("Scope modules", "AR-16, FAL, G3, M249, M1903, Dragunov"))):
        out.append(text(110, y + 160 + i * 62, f"*{what}*", 38, INK) + text(500, y + 160 + i * 62, guns, 38, INK))
    out.append(text(110, y + 84, "WHAT FITS WHAT", 46, RUST, 900, spacing=3))
    draw("getting-started", y + 380, "".join(out))


controls()
screen()
fitting()
